#include "JapaneseTextShaper.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QSettings>
#include <QTransform>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <memory>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <hb.h>
#include <hb-ft.h>

namespace JapaneseTextShaper
{
namespace
{

bool textNeedsCjkGlyphs(const QString &s)
{
    for (const QChar &ch : s) {
        if (ch.unicode() >= 0x2E80u) {
            return true;
        }
    }
    return false;
}

/* Full W3C jlreq Kinsoku Shori character tables */
bool isKinsokuLineStartProhibited(QChar ch)
{
    static const QString kGyoto = QStringLiteral(
        "、。，．・：；？！゛゜ヽヾゝゞ々ー’”）〕］｝〉》」』】°′″℃"
        "ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ.,!?;:)]}");
    return kGyoto.contains(ch);
}

bool isKinsokuLineEndProhibited(QChar ch)
{
    static const QString kGyomatsu = QStringLiteral("‘“（〔［｛〈《「『【([{");
    return kGyomatsu.contains(ch);
}

bool isExclOrQuest(QChar ch)
{
    return ch == QLatin1Char('!') || ch == QLatin1Char('?')
        || ch == QChar(0xFF01) || ch == QChar(0xFF1F);
}

struct OutlineDecomposeCtx
{
    QPainterPath *path = nullptr;
    double originX = 0.0;
    double originY = 0.0;
    double scaleX = 1.0;
    double scaleY = 1.0;
    double cosA = 1.0;
    double sinA = 0.0;
    bool rotated = false;

    QPointF mapPt(const FT_Vector *v) const
    {
        const double lx = (static_cast<double>(v->x) / 64.0) * scaleX;
        const double ly = -(static_cast<double>(v->y) / 64.0) * scaleY;
        if (!rotated) {
            return QPointF(originX + lx, originY + ly);
        }
        return QPointF(originX + lx * cosA - ly * sinA, originY + lx * sinA + ly * cosA);
    }
};

int ftMoveTo(const FT_Vector *to, void *user)
{
    auto *ctx = static_cast<OutlineDecomposeCtx *>(user);
    ctx->path->moveTo(ctx->mapPt(to));
    return 0;
}

int ftLineTo(const FT_Vector *to, void *user)
{
    auto *ctx = static_cast<OutlineDecomposeCtx *>(user);
    ctx->path->lineTo(ctx->mapPt(to));
    return 0;
}

int ftConicTo(const FT_Vector *control, const FT_Vector *to, void *user)
{
    auto *ctx = static_cast<OutlineDecomposeCtx *>(user);
    ctx->path->quadTo(ctx->mapPt(control), ctx->mapPt(to));
    return 0;
}

int ftCubicTo(const FT_Vector *c1, const FT_Vector *c2, const FT_Vector *to, void *user)
{
    auto *ctx = static_cast<OutlineDecomposeCtx *>(user);
    ctx->path->cubicTo(ctx->mapPt(c1), ctx->mapPt(c2), ctx->mapPt(to));
    return 0;
}

void decomposeGlyphOutline(
    FT_Face face,
    unsigned int glyphId,
    double originX,
    double originY,
    QPainterPath &outPath,
    double scaleX = 1.0,
    double scaleY = 1.0,
    double angleRad = 0.0)
{
    if (!face || glyphId == 0) return;
    if (FT_Load_Glyph(face, glyphId, FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING) != 0) return;
    if (face->glyph->format != FT_GLYPH_FORMAT_OUTLINE || face->glyph->outline.n_contours <= 0) return;

    OutlineDecomposeCtx ctx;
    ctx.path = &outPath;
    ctx.originX = originX;
    ctx.originY = originY;
    ctx.scaleX = scaleX;
    ctx.scaleY = scaleY;
    if (std::abs(angleRad) > 1e-5) {
        ctx.rotated = true;
        ctx.cosA = std::cos(angleRad);
        ctx.sinA = std::sin(angleRad);
    }

    FT_Outline_Funcs funcs = {};
    funcs.move_to = &ftMoveTo;
    funcs.line_to = &ftLineTo;
    funcs.conic_to = &ftConicTo;
    funcs.cubic_to = &ftCubicTo;
    funcs.shift = 0;
    funcs.delta = 0;
    FT_Outline_Decompose(&face->glyph->outline, &funcs, &ctx);
}

struct CachedFaceEntry
{
    QByteArray fontBytes;
    FT_Face ftFace = nullptr;
    hb_font_t *hbFont = nullptr;
    double currentPx = 0.0;

    ~CachedFaceEntry()
    {
        if (hbFont) hb_font_destroy(hbFont);
        if (ftFace) FT_Done_Face(ftFace);
    }
};

struct FontRegistryEntry
{
    QString familyLower;
    QString familyName;
    QString filePath;
    int faceIndex = 0;
    bool bold = false;
    bool italic = false;
};

class ShaperEngine
{
public:
    static ShaperEngine &instance()
    {
        static ShaperEngine eng;
        return eng;
    }

    QMutex mutex;

    bool ensureInitLocked()
    {
        if (m_initTried) return m_ftLib != nullptr;
        m_initTried = true;
        if (FT_Init_FreeType(&m_ftLib) != 0) {
            m_ftLib = nullptr;
            return false;
        }
        buildWindowsFontIndexLocked();
        return true;
    }

    bool faceCoversCjkLocked(const ResolvedFontFace &rf)
    {
        if (!rf.valid) return false;
        CachedFaceEntry *e = getFaceLocked(rf, 16.0);
        if (!e || !e->ftFace) return false;
        return FT_Get_Char_Index(e->ftFace, 0x3042u) != 0 || FT_Get_Char_Index(e->ftFace, 0x300Cu) != 0;
    }

    ResolvedFontFace resolveLocked(const QString &requestedFamily, bool bold, bool italic, const QString &fileOverride, bool requireCjk = false)
    {
        ResolvedFontFace res;
        if (!ensureInitLocked()) return res;

        if (!fileOverride.trimmed().isEmpty() && QFileInfo::exists(fileOverride)) {
            res.filePath = fileOverride;
            res.faceIndex = 0;
            res.familyName = QFileInfo(fileOverride).completeBaseName();
            res.valid = true;
            return res;
        }

        auto findBestForFamily = [&](const QString &fam) -> ResolvedFontFace {
            const QString key = fam.trimmed().toLower();
            if (key.isEmpty()) return {};
            const FontRegistryEntry *best = nullptr;
            int bestScore = -1000;
            for (const FontRegistryEntry &e : m_fontIndex) {
                if (e.familyLower == key || e.familyLower.startsWith(key + QLatin1Char(' '))) {
                    int score = (e.familyLower == key) ? 100 : 60;
                    if (e.bold == bold) score += 20;
                    if (e.italic == italic) score += 10;
                    if (score > bestScore) {
                        bestScore = score;
                        best = &e;
                    }
                }
            }
            if (best) {
                return ResolvedFontFace{best->filePath, best->faceIndex, best->familyName, true};
            }
            return {};
        };

        if (!requestedFamily.trimmed().isEmpty()) {
            ResolvedFontFace direct = findBestForFamily(requestedFamily);
            if (direct.valid && (!requireCjk || faceCoversCjkLocked(direct))) {
                return direct;
            }
        }

        /* Japanese-first manga fallback chain (fonts with full OpenType vert/vrt2 tables) */
        static const QStringList kFallbacks = {
            QStringLiteral("Yu Gothic"),
            QStringLiteral("Yu Mincho"),
            QStringLiteral("MS Gothic"),
            QStringLiteral("MS Mincho"),
            QStringLiteral("Meiryo"),
            QStringLiteral("BIZ UDGothic"),
            QStringLiteral("Microsoft YaHei"),
            QStringLiteral("Malgun Gothic"),
            QStringLiteral("Segoe UI"),
            QStringLiteral("Arial")
        };
        for (const QString &fb : kFallbacks) {
            ResolvedFontFace hit = findBestForFamily(fb);
            if (hit.valid && (!requireCjk || faceCoversCjkLocked(hit))) {
                return hit;
            }
        }

        /* Direct well-known Windows font paths as last resort */
        static const QStringList kDirectPaths = {
            QStringLiteral("C:/Windows/Fonts/YuGothR.ttc"),
            QStringLiteral("C:/Windows/Fonts/msgothic.ttc"),
            QStringLiteral("C:/Windows/Fonts/msyh.ttc"),
            QStringLiteral("C:/Windows/Fonts/segoeui.ttf"),
            QStringLiteral("C:/Windows/Fonts/arial.ttf")
        };
        for (const QString &dp : kDirectPaths) {
            if (QFileInfo::exists(dp)) {
                ResolvedFontFace cand{dp, 0, QFileInfo(dp).completeBaseName(), true};
                if (!requireCjk || faceCoversCjkLocked(cand)) {
                    return cand;
                }
            }
        }
        return res;
    }

    CachedFaceEntry *getFaceLocked(const ResolvedFontFace &rf, double pixelSize)
    {
        if (!rf.valid || !ensureInitLocked()) return nullptr;
        const QString key = rf.filePath + QLatin1Char('#') + QString::number(rf.faceIndex);
        auto it = m_faces.find(key);
        CachedFaceEntry *entry = nullptr;
        if (it != m_faces.end()) {
            entry = it.value().get();
        } else {
            auto created = std::make_shared<CachedFaceEntry>();
            QFile f(rf.filePath);
            if (!f.open(QIODevice::ReadOnly)) {
                return nullptr;
            }
            created->fontBytes = f.readAll();
            f.close();
            if (created->fontBytes.isEmpty()) {
                return nullptr;
            }
            if (FT_New_Memory_Face(
                    m_ftLib,
                    reinterpret_cast<const FT_Byte *>(created->fontBytes.constData()),
                    static_cast<FT_Long>(created->fontBytes.size()),
                    static_cast<FT_Long>(rf.faceIndex),
                    &created->ftFace) != 0
                || !created->ftFace) {
                return nullptr;
            }
            FT_Select_Charmap(created->ftFace, FT_ENCODING_UNICODE);
            created->hbFont = hb_ft_font_create_referenced(created->ftFace);
            if (!created->hbFont) return nullptr;
            hb_ft_font_set_load_flags(created->hbFont, FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING);
            entry = created.get();
            m_faces.insert(key, created);
        }

        const double clampedPx = std::clamp(pixelSize, 4.0, 1024.0);
        if (std::abs(entry->currentPx - clampedPx) > 0.05) {
            const FT_F26Dot6 size266 = static_cast<FT_F26Dot6>(std::llround(clampedPx * 64.0));
            FT_Set_Char_Size(entry->ftFace, 0, size266, 72, 72);
            hb_ft_font_changed(entry->hbFont);
            entry->currentPx = clampedPx;
        }
        return entry;
    }

private:
    ShaperEngine() = default;
    ~ShaperEngine()
    {
        m_faces.clear();
        if (m_ftLib) {
            FT_Done_FreeType(m_ftLib);
            m_ftLib = nullptr;
        }
    }

    void indexFontFileLocked(const QString &fullPath)
    {
        const QString ext = QFileInfo(fullPath).suffix().toLower();
        if (ext != QLatin1String("ttf") && ext != QLatin1String("otf") && ext != QLatin1String("ttc")) {
            return;
        }
        QFile fontFile(fullPath);
        if (!fontFile.open(QIODevice::ReadOnly)) {
            return;
        }
        const QByteArray bytes = fontFile.readAll();
        fontFile.close();
        if (bytes.isEmpty()) {
            return;
        }
        const auto *memPtr = reinterpret_cast<const FT_Byte *>(bytes.constData());
        const FT_Long memLen = static_cast<FT_Long>(bytes.size());
        FT_Face probe = nullptr;
        if (FT_New_Memory_Face(m_ftLib, memPtr, memLen, -1, &probe) != 0 || !probe) {
            return;
        }
        const FT_Long numFaces = std::clamp<FT_Long>(probe->num_faces, 1, 16);
        FT_Done_Face(probe);

        for (FT_Long fi = 0; fi < numFaces; ++fi) {
            FT_Face f = nullptr;
            if (FT_New_Memory_Face(m_ftLib, memPtr, memLen, fi, &f) != 0 || !f) continue;
            if (f->family_name) {
                FontRegistryEntry ent;
                ent.familyName = QString::fromUtf8(f->family_name);
                ent.familyLower = ent.familyName.toLower();
                ent.filePath = fullPath;
                ent.faceIndex = static_cast<int>(fi);
                ent.bold = (f->style_flags & FT_STYLE_FLAG_BOLD) != 0;
                ent.italic = (f->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
                m_fontIndex.append(ent);
            }
            FT_Done_Face(f);
        }
    }

    void buildWindowsFontIndexLocked()
    {
        const QString winFontsDir = QStringLiteral("C:/Windows/Fonts");
        QSet<QString> seenFiles;

        auto scanRegistry = [&](const QString &regPath) {
            QSettings reg(regPath, QSettings::NativeFormat);
            for (const QString &key : reg.childKeys()) {
                QString val = reg.value(key).toString().trimmed();
                if (val.isEmpty()) continue;
                QString fullPath = QFileInfo(val).isAbsolute() ? val : QDir(winFontsDir).filePath(val);
                const QString canon = fullPath.toLower();
                if (!seenFiles.contains(canon) && QFileInfo::exists(fullPath)) {
                    seenFiles.insert(canon);
                    indexFontFileLocked(fullPath);
                }
            }
        };

        /* Prioritize key CJK + Latin fonts first so indexing is fast and always deterministic */
        const QStringList priorityFiles = {
            QStringLiteral("YuGothR.ttc"), QStringLiteral("YuGothM.ttc"), QStringLiteral("YuGothB.ttc"),
            QStringLiteral("YuGothL.ttc"), QStringLiteral("yumin.ttf"), QStringLiteral("yumindb.ttf"),
            QStringLiteral("msgothic.ttc"), QStringLiteral("msmincho.ttc"), QStringLiteral("meiryo.ttc"),
            QStringLiteral("meiryob.ttc"), QStringLiteral("BIZ-UDGothicR.ttc"), QStringLiteral("BIZ-UDMinchoM.ttc"),
            QStringLiteral("msyh.ttc"), QStringLiteral("malgun.ttf"),
            QStringLiteral("segoeui.ttf"), QStringLiteral("segoeuib.ttf"),
            QStringLiteral("arial.ttf"), QStringLiteral("arialbd.ttf")
        };
        for (const QString &pf : priorityFiles) {
            const QString fp = QDir(winFontsDir).filePath(pf);
            const QString canon = fp.toLower();
            if (!seenFiles.contains(canon) && QFileInfo::exists(fp)) {
                seenFiles.insert(canon);
                indexFontFileLocked(fp);
            }
        }
        scanRegistry(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts"));
        scanRegistry(QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts"));
    }

    bool m_initTried = false;
    FT_Library m_ftLib = nullptr;
    QVector<FontRegistryEntry> m_fontIndex;
    QHash<QString, std::shared_ptr<CachedFaceEntry>> m_faces;
};

/* Inline ruby parser: "「[必殺|ひっさつ]の[一撃|いちげき]!!」" -> sequence of tokens */
struct VAtom
{
    QString text;
    QString ruby; // non-empty when this atom carries per-span ruby
    int rubyGroupId = -1;
    bool isTateChuYoko = false;
    bool isNewline = false;
};

QVector<VAtom> parseVerticalAtoms(const QString &raw, bool *hasInlineRubyOut)
{
    QVector<VAtom> atoms;
    if (hasInlineRubyOut) *hasInlineRubyOut = false;
    int nextRubyGroup = 1;

    auto emitPlainRun = [&](const QString &seg, const QString &rubyText, int rubyGroup) {
        const int n = static_cast<int>(seg.size());
        for (int i = 0; i < n; ++i) {
            const QChar c = seg[i];
            if (c == QLatin1Char('\r')) continue;
            if (c == QLatin1Char('\n')) {
                atoms.append({QString(), QString(), -1, false, true});
                continue;
            }
            /* Tate-chu-yoko: 2-3 digit runs or 2-char !/? runs (when not inside a ruby span) */
            if (rubyGroup < 0) {
                if (c.isDigit() && (i == 0 || !seg[i - 1].isDigit())) {
                    int runEnd = i + 1;
                    while (runEnd < n && seg[runEnd].isDigit()) ++runEnd;
                    const int runLen = runEnd - i;
                    if (runLen >= 2 && runLen <= 3) {
                        atoms.append({seg.mid(i, runLen), QString(), -1, true, false});
                        i = runEnd - 1;
                        continue;
                    }
                }
                if (isExclOrQuest(c) && i + 1 < n && isExclOrQuest(seg[i + 1])) {
                    int runEnd = i + 2;
                    if (runEnd < n && isExclOrQuest(seg[runEnd])) ++runEnd; // up to 3 chars e.g. "!?!"
                    atoms.append({seg.mid(i, runEnd - i), QString(), -1, true, false});
                    i = runEnd - 1;
                    continue;
                }
            }
            if (c.isHighSurrogate() && i + 1 < n && seg[i + 1].isLowSurrogate()) {
                atoms.append({seg.mid(i, 2), rubyText, rubyGroup, false, false});
                ++i;
                continue;
            }
            atoms.append({QString(c), rubyText, rubyGroup, false, false});
        }
    };

    const int len = static_cast<int>(raw.size());
    int pos = 0;
    while (pos < len) {
        const int openB = raw.indexOf(QLatin1Char('['), pos);
        if (openB < 0) {
            emitPlainRun(raw.mid(pos), QString(), -1);
            break;
        }
        const int bar = raw.indexOf(QLatin1Char('|'), openB + 1);
        const int closeB = (bar > openB) ? raw.indexOf(QLatin1Char(']'), bar + 1) : -1;
        if (bar > openB + 1 && closeB > bar + 1 && (closeB - openB) < 64) {
            if (openB > pos) {
                emitPlainRun(raw.mid(pos, openB - pos), QString(), -1);
            }
            const QString base = raw.mid(openB + 1, bar - openB - 1);
            const QString ruby = raw.mid(bar + 1, closeB - bar - 1);
            if (hasInlineRubyOut) *hasInlineRubyOut = true;
            emitPlainRun(base, ruby, nextRubyGroup++);
            pos = closeB + 1;
        } else {
            emitPlainRun(raw.mid(pos, openB - pos + 1), QString(), -1);
            pos = openB + 1;
        }
    }
    return atoms;
}

QVector<QVector<VAtom>> breakVerticalColumns(const QVector<VAtom> &atoms, int maxCellsPerCol)
{
    const int cap = std::max(2, maxCellsPerCol);
    QVector<QVector<VAtom>> cols;
    QVector<VAtom> cur;

    for (int i = 0; i < atoms.size(); ++i) {
        const VAtom &a = atoms[i];
        if (a.isNewline) {
            cols.append(cur);
            cur.clear();
            continue;
        }
        if (cur.size() >= cap) {
            /* jlreq burasage (hanging punctuation) for gyoto-kinsoku characters */
            if (!a.isTateChuYoko && a.text.size() == 1
                && isKinsokuLineStartProhibited(a.text[0])
                && cur.size() == cap) {
                cur.append(a);
                cols.append(cur);
                cur.clear();
                continue;
            }
            cols.append(cur);
            cur.clear();
        } else if (cur.size() == cap - 1 && i + 1 < atoms.size() && !atoms[i + 1].isNewline) {
            /* jlreq gyomatsu-kinsoku: never leave opening brackets stranded at column foot */
            if (!a.isTateChuYoko && a.text.size() == 1 && isKinsokuLineEndProhibited(a.text[0])) {
                cols.append(cur);
                cur.clear();
            }
        }
        cur.append(a);
    }
    if (!cur.isEmpty() || cols.isEmpty()) {
        cols.append(cur);
    }
    return cols;
}

const hb_feature_t kVerticalFeatures[5] = {
    { HB_TAG('v','e','r','t'), 1, 0, static_cast<unsigned int>(-1) },
    { HB_TAG('v','r','t','2'), 1, 0, static_cast<unsigned int>(-1) },
    { HB_TAG('v','h','a','l'), 1, 0, static_cast<unsigned int>(-1) },
    { HB_TAG('h','a','l','t'), 1, 0, static_cast<unsigned int>(-1) },
    { HB_TAG('k','e','r','n'), 1, 0, static_cast<unsigned int>(-1) }
};

void shapeAndAppendVerticalRun(
    CachedFaceEntry *entry,
    const QString &runText,
    double colCenterX,
    double &penY,
    double emPx,
    double lineHeightFactor,
    QPainterPath &outPath,
    int &glyphCountOut)
{
    if (!entry || !entry->hbFont || runText.isEmpty()) return;

    hb_buffer_t *buf = hb_buffer_create();
    const QByteArray utf8 = runText.toUtf8();
    hb_buffer_add_utf8(buf, utf8.constData(), utf8.size(), 0, utf8.size());
    hb_buffer_set_direction(buf, HB_DIRECTION_TTB);
    hb_buffer_set_script(buf, HB_SCRIPT_HAN);
    hb_buffer_set_language(buf, hb_language_from_string("ja", 2));
    hb_shape(entry->hbFont, buf, kVerticalFeatures, 5);

    unsigned int count = 0;
    const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(buf, &count);
    const hb_glyph_position_t *positions = hb_buffer_get_glyph_positions(buf, &count);

    for (unsigned int i = 0; i < count; ++i) {
        const unsigned int gid = infos[i].codepoint;
        /* HarfBuzz HB_DIRECTION_TTB already subtracts glyph v_origin into x_offset/y_offset;
           applying offsets directly maps FreeType horizontal outlines to the vertical cell at (colCenterX, penY). */
        const double drawX = colCenterX + static_cast<double>(positions[i].x_offset) / 64.0;
        const double drawY = penY - static_cast<double>(positions[i].y_offset) / 64.0;
        decomposeGlyphOutline(entry->ftFace, gid, drawX, drawY, outPath);
        ++glyphCountOut;

        const double advDown = std::max(emPx * 0.45, static_cast<double>(-positions[i].y_advance) / 64.0) * lineHeightFactor;
        penY += advDown;
    }

    hb_buffer_destroy(buf);
}

void shapeAndAppendTateChuYoko(
    CachedFaceEntry *entry,
    const QString &tcyText,
    double colCenterX,
    double &penY,
    double emPx,
    double lineHeightFactor,
    QPainterPath &outPath,
    int &glyphCountOut)
{
    if (!entry || !entry->hbFont || tcyText.isEmpty()) return;

    hb_buffer_t *buf = hb_buffer_create();
    const QByteArray utf8 = tcyText.toUtf8();
    hb_buffer_add_utf8(buf, utf8.constData(), utf8.size(), 0, utf8.size());
    hb_buffer_set_direction(buf, HB_DIRECTION_LTR);
    hb_buffer_set_script(buf, HB_SCRIPT_LATIN);
    hb_buffer_set_language(buf, hb_language_from_string("ja", 2));
    const hb_feature_t tcyFeats[1] = {
        { HB_TAG('k','e','r','n'), 1, 0, static_cast<unsigned int>(-1) }
    };
    hb_shape(entry->hbFont, buf, tcyFeats, 1);

    unsigned int count = 0;
    const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(buf, &count);
    const hb_glyph_position_t *positions = hb_buffer_get_glyph_positions(buf, &count);

    double totalAdvX = 0.0;
    for (unsigned int i = 0; i < count; ++i) {
        totalAdvX += static_cast<double>(positions[i].x_advance) / 64.0;
    }
    const double targetMaxW = emPx * 0.94;
    const double scaleX = (totalAdvX > targetMaxW && totalAdvX > 1.0) ? (targetMaxW / totalAdvX) : 0.86;
    const double scaleY = 0.86;
    const double drawTotalW = totalAdvX * scaleX;
    double penX = colCenterX - drawTotalW * 0.5;
    const double baselineY = penY + emPx * 0.82;

    for (unsigned int i = 0; i < count; ++i) {
        const unsigned int gid = infos[i].codepoint;
        const double gx = penX + (static_cast<double>(positions[i].x_offset) / 64.0) * scaleX;
        const double gy = baselineY - (static_cast<double>(positions[i].y_offset) / 64.0) * scaleY;
        decomposeGlyphOutline(entry->ftFace, gid, gx, gy, outPath, scaleX, scaleY);
        ++glyphCountOut;
        penX += (static_cast<double>(positions[i].x_advance) / 64.0) * scaleX;
    }

    hb_buffer_destroy(buf);
    penY += emPx * lineHeightFactor;
}

} // namespace

ResolvedFontFace resolveFontFace(const QString &requestedFamily, bool bold, bool italic, const QString &fileOverride)
{
    ShaperEngine &eng = ShaperEngine::instance();
    QMutexLocker lk(&eng.mutex);
    return eng.resolveLocked(requestedFamily, bold, italic, fileOverride);
}

ShapedVerticalLayout layoutVertical(const QString &text, const QRectF &targetRect, const VerticalLayoutOptions &options)
{
    ShapedVerticalLayout result;
    if (text.trimmed().isEmpty() || targetRect.width() < 4.0 || targetRect.height() < 4.0) {
        return result;
    }

    ShaperEngine &eng = ShaperEngine::instance();
    QMutexLocker lk(&eng.mutex);

    const bool needCjk = textNeedsCjkGlyphs(text) || textNeedsCjkGlyphs(options.rubyText);
    const ResolvedFontFace rf = eng.resolveLocked(options.fontFamily, options.bold, options.italic, options.fontFileOverride, needCjk);
    if (!rf.valid) {
        return result;
    }
    const double emPx = std::clamp(options.fontSizePx, 5.0, 512.0);
    CachedFaceEntry *entry = eng.getFaceLocked(rf, emPx);
    if (!entry) {
        return result;
    }

    result.usedHarfBuzz = true;
    result.resolvedFontPath = rf.filePath;
    result.resolvedFaceIndex = rf.faceIndex;

    bool hasInlineRuby = false;
    const QVector<VAtom> atoms = parseVerticalAtoms(text, &hasInlineRuby);
    const double cellH = std::max(6.0, emPx * options.lineHeightFactor);
    const double colPitch = std::max(7.0, emPx * options.columnPitchFactor);
    const int maxCellsPerCol = std::max(2, static_cast<int>(std::floor(targetRect.height() / cellH)));
    const QVector<QVector<VAtom>> cols = breakVerticalColumns(atoms, maxCellsPerCol);

    result.columnCount = static_cast<int>(cols.size());
    const bool hasBalloonRuby = !hasInlineRuby && options.rubyEnabled && !options.rubyText.trimmed().isEmpty();
    const double rubyAllowance = (hasInlineRuby || hasBalloonRuby) ? (emPx * 0.56) : 0.0;
    const double totalW = result.columnCount * colPitch + rubyAllowance;
    const double startRightX = targetRect.center().x() + totalW * 0.5 - rubyAllowance;

    int longestCol = 1;
    for (const auto &c : cols) {
        longestCol = std::max(longestCol, static_cast<int>(c.size()));
    }
    const double estBlockH = std::min(targetRect.height(), longestCol * cellH);
    const double startTopY = targetRect.center().y() - estBlockH * 0.5;

    struct PendingRubySpan
    {
        int rubyGroupId = -1;
        QString rubyText;
        double colRightShoulderX = 0.0;
        double spanTopY = 0.0;
        double spanBottomY = 0.0;
    };
    QVector<PendingRubySpan> pendingRubies;
    QSet<int> emittedRubyGroups;

    double maxColBottom = startTopY;
    for (int colIdx = 0; colIdx < cols.size(); ++colIdx) {
        const double colCenterX = startRightX - colIdx * colPitch - colPitch * 0.5;
        const QVector<VAtom> &col = cols[colIdx];
        double penY = startTopY;

        int i = 0;
        while (i < col.size()) {
            const VAtom &a = col[i];
            if (a.isTateChuYoko) {
                shapeAndAppendTateChuYoko(entry, a.text, colCenterX, penY, emPx, options.lineHeightFactor,
                                          result.mainGlyphPath, result.shapedGlyphCount);
                ++result.tateChuYokoCount;
                ++i;
                continue;
            }
            if (a.rubyGroupId >= 0) {
                const int grp = a.rubyGroupId;
                const QString rTxt = a.ruby;
                QString baseRun;
                while (i < col.size() && col[i].rubyGroupId == grp) {
                    baseRun += col[i].text;
                    ++i;
                }
                const double spanTop = penY;
                shapeAndAppendVerticalRun(entry, baseRun, colCenterX, penY, emPx, options.lineHeightFactor,
                                          result.mainGlyphPath, result.shapedGlyphCount);
                if (!emittedRubyGroups.contains(grp)) {
                    emittedRubyGroups.insert(grp);
                    pendingRubies.append({grp, rTxt, colCenterX + emPx * 0.72, spanTop, penY});
                }
                continue;
            }
            /* Batch contiguous non-TCY, non-ruby vertical characters so HarfBuzz kern/vert runs across the whole run */
            QString run;
            while (i < col.size() && !col[i].isTateChuYoko && col[i].rubyGroupId < 0) {
                run += col[i].text;
                ++i;
            }
            shapeAndAppendVerticalRun(entry, run, colCenterX, penY, emPx, options.lineHeightFactor,
                                      result.mainGlyphPath, result.shapedGlyphCount);
        }
        maxColBottom = std::max(maxColBottom, penY);
    }

    if (hasBalloonRuby && !cols.isEmpty()) {
        const double firstColCenterX = startRightX - colPitch * 0.5;
        pendingRubies.append({-1, options.rubyText.trimmed(), firstColCenterX + emPx * 0.74, startTopY, maxColBottom});
    }

    if (!pendingRubies.isEmpty()) {
        const double rubyPx = std::max(4.5, emPx * 0.48);
        CachedFaceEntry *rubyEntry = eng.getFaceLocked(rf, rubyPx);
        if (rubyEntry) {
            for (const PendingRubySpan &rs : pendingRubies) {
                const double spanCenterY = (rs.spanTopY + rs.spanBottomY) * 0.5;
                const double estRubyH = rs.rubyText.size() * rubyPx * 0.96;
                double rPenY = std::max(targetRect.top(), spanCenterY - estRubyH * 0.5);
                int rGlyphs = 0;
                shapeAndAppendVerticalRun(rubyEntry, rs.rubyText, rs.colRightShoulderX, rPenY, rubyPx, 0.96,
                                          result.rubyGlyphPath, rGlyphs);
                if (rGlyphs > 0) ++result.rubySpanCount;
            }
            /* Restore main face size */
            eng.getFaceLocked(rf, emPx);
        }
    }

    result.boundingRect = result.mainGlyphPath.boundingRect();
    if (!result.rubyGlyphPath.isEmpty()) {
        result.boundingRect = result.boundingRect.united(result.rubyGlyphPath.boundingRect());
    }
    const double actualH = maxColBottom - startTopY;
    result.overflows = (totalW > targetRect.width() + 1.5) || (actualH > targetRect.height() + cellH * 0.55);
    return result;
}

double fitVerticalFontSizePx(const QString &text, const QRectF &targetRect, const VerticalLayoutOptions &options, double minPx, double maxPx)
{
    double lo = std::max(4.0, minPx);
    double hi = std::max(lo, std::min(maxPx, options.fontSizePx > 0.0 ? options.fontSizePx : maxPx));
    VerticalLayoutOptions probe = options;
    probe.fontSizePx = hi;
    if (!layoutVertical(text, targetRect, probe).overflows) {
        return hi;
    }
    double best = lo;
    for (int iter = 0; iter < 10; ++iter) {
        const double mid = (lo + hi) * 0.5;
        probe.fontSizePx = mid;
        if (layoutVertical(text, targetRect, probe).overflows) {
            hi = mid;
        } else {
            best = mid;
            lo = mid;
        }
    }
    return best;
}

ShapedPathText layoutTextOnPath(const QString &text, const QPainterPath &baselinePath, const VerticalLayoutOptions &options)
{
    ShapedPathText out;
    const double pathLen = baselinePath.length();
    if (text.trimmed().isEmpty() || pathLen < 8.0) return out;

    ShaperEngine &eng = ShaperEngine::instance();
    QMutexLocker lk(&eng.mutex);

    const bool needCjk = textNeedsCjkGlyphs(text) || textNeedsCjkGlyphs(options.rubyText);
    const ResolvedFontFace rf = eng.resolveLocked(options.fontFamily, options.bold, options.italic, options.fontFileOverride, needCjk);
    if (!rf.valid) return out;
    const double emPx = std::clamp(options.fontSizePx, 6.0, 512.0);
    CachedFaceEntry *entry = eng.getFaceLocked(rf, emPx);
    if (!entry) return out;

    out.usedHarfBuzz = true;
    out.resolvedFontPath = rf.filePath;

    hb_buffer_t *buf = hb_buffer_create();
    const QByteArray utf8 = text.toUtf8();
    hb_buffer_add_utf8(buf, utf8.constData(), utf8.size(), 0, utf8.size());
    hb_buffer_guess_segment_properties(buf);
    hb_shape(entry->hbFont, buf, nullptr, 0);

    unsigned int count = 0;
    const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(buf, &count);
    const hb_glyph_position_t *positions = hb_buffer_get_glyph_positions(buf, &count);

    double totalAdv = 0.0;
    for (unsigned int i = 0; i < count; ++i) {
        totalAdv += static_cast<double>(positions[i].x_advance) / 64.0;
    }

    /* Auto-fit text font size so glyphs never clamp and pile up at the path end (t=1.0). */
    if (totalAdv > pathLen * 0.94 && totalAdv > 1.0) {
        const double fitScale = (pathLen * 0.92) / totalAdv;
        const double fittedPx = std::max(6.0, emPx * fitScale);
        entry = eng.getFaceLocked(rf, fittedPx);
        if (entry) {
            hb_buffer_destroy(buf);
            buf = hb_buffer_create();
            hb_buffer_add_utf8(buf, utf8.constData(), utf8.size(), 0, utf8.size());
            hb_buffer_guess_segment_properties(buf);
            hb_shape(entry->hbFont, buf, nullptr, 0);
            infos = hb_buffer_get_glyph_infos(buf, &count);
            positions = hb_buffer_get_glyph_positions(buf, &count);
            totalAdv = 0.0;
            for (unsigned int i = 0; i < count; ++i) {
                totalAdv += static_cast<double>(positions[i].x_advance) / 64.0;
            }
        }
    }
    double dist = std::max(0.0, (pathLen - totalAdv) * 0.5);

    for (unsigned int i = 0; i < count; ++i) {
        const double adv = static_cast<double>(positions[i].x_advance) / 64.0;
        const double midDist = std::clamp(dist + adv * 0.5, 0.0, pathLen);
        const qreal t = baselinePath.percentAtLength(midDist);
        const QPointF pt = baselinePath.pointAtPercent(t);
        /* QPainterPath::angleAtPercent returns CCW degrees from +X; negate for Qt +Y-down rotation */
        const double angleRad = qDegreesToRadians(-baselinePath.angleAtPercent(t));
        const double halfAdv = adv * 0.5;
        const double ox = pt.x() - std::cos(angleRad) * halfAdv;
        const double oy = pt.y() - std::sin(angleRad) * halfAdv;
        decomposeGlyphOutline(entry->ftFace, infos[i].codepoint, ox, oy, out.glyphPath, 1.0, 1.0, angleRad);
        ++out.shapedGlyphCount;
        dist += adv;
    }

    hb_buffer_destroy(buf);
    return out;
}

QVector<unsigned int> shapeVerticalGlyphIds(const QString &text, const VerticalLayoutOptions &options, bool enableVertFeatures)
{
    QVector<unsigned int> ids;
    ShaperEngine &eng = ShaperEngine::instance();
    QMutexLocker lk(&eng.mutex);

    const bool needCjk = textNeedsCjkGlyphs(text) || textNeedsCjkGlyphs(options.rubyText);
    const ResolvedFontFace rf = eng.resolveLocked(options.fontFamily, options.bold, options.italic, options.fontFileOverride, needCjk);
    if (!rf.valid) return ids;
    CachedFaceEntry *entry = eng.getFaceLocked(rf, std::clamp(options.fontSizePx, 8.0, 256.0));
    if (!entry) return ids;

    hb_buffer_t *buf = hb_buffer_create();
    const QByteArray utf8 = text.toUtf8();
    hb_buffer_add_utf8(buf, utf8.constData(), utf8.size(), 0, utf8.size());
    hb_buffer_set_direction(buf, enableVertFeatures ? HB_DIRECTION_TTB : HB_DIRECTION_LTR);
    hb_buffer_set_script(buf, HB_SCRIPT_HAN);
    hb_buffer_set_language(buf, hb_language_from_string("ja", 2));
    hb_shape(entry->hbFont, buf, enableVertFeatures ? kVerticalFeatures : nullptr, enableVertFeatures ? 5 : 0);

    unsigned int count = 0;
    const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(buf, &count);
    ids.reserve(static_cast<int>(count));
    for (unsigned int i = 0; i < count; ++i) {
        ids.append(infos[i].codepoint);
    }
    hb_buffer_destroy(buf);
    return ids;
}

} // namespace JapaneseTextShaper
