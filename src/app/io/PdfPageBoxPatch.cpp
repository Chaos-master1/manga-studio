#include "PdfPageBoxPatch.h"

#include <QByteArray>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QString>
#include <QtGlobal>
#include <algorithm>
#include <zlib.h>

namespace
{

bool isPdfDelimiterOrSpace(char c)
{
    return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']'
        || c == '{' || c == '}' || c == '/' || c == '%' || c == ' ' || c == '\t'
        || c == '\r' || c == '\n' || c == '\f' || c == '\0';
}

qsizetype skipSpace(const QByteArray &b, qsizetype p, qsizetype maxEnd)
{
    while (p < maxEnd && (b[p] == ' ' || b[p] == '\t' || b[p] == '\r' || b[p] == '\n' || b[p] == '\f')) {
        ++p;
    }
    return p;
}

/* Returns index just past matching '>>' for dict starting with '<<' at openPos, or -1. Pure byte math. */
qsizetype balancedDictEnd(const QByteArray &bytes, qsizetype openPos, qsizetype maxEnd)
{
    if (openPos < 0 || openPos + 1 >= maxEnd || bytes[openPos] != '<' || bytes[openPos + 1] != '<') return -1;
    qsizetype i = openPos;
    int depth = 0;
    int parenDepth = 0;
    while (i + 1 < maxEnd) {
        const char c = bytes[i];
        if (parenDepth > 0) {
            if (c == '\\') { i += 2; continue; }
            if (c == '(') ++parenDepth;
            else if (c == ')') --parenDepth;
            ++i;
            continue;
        }
        if (c == '(') { ++parenDepth; ++i; continue; }
        if (c == '%') {
            while (i < maxEnd && bytes[i] != '\n' && bytes[i] != '\r') ++i;
            continue;
        }
        if (c == '<' && bytes[i + 1] == '<') { ++depth; i += 2; continue; }
        if (c == '>' && bytes[i + 1] == '>') {
            --depth;
            i += 2;
            if (depth == 0) return i;
            continue;
        }
        ++i;
    }
    return -1;
}

bool extractBalancedDict(const QByteArray &bytes, qsizetype fromPos, qsizetype maxEnd, QByteArray &outDict)
{
    const qsizetype openPos = bytes.indexOf("<<", fromPos);
    if (openPos < 0 || openPos >= maxEnd) return false;
    const qsizetype endPos = balancedDictEnd(bytes, openPos, maxEnd);
    if (endPos < 0 || endPos > maxEnd) return false;
    outDict = bytes.mid(openPos, endPos - openPos);
    return true;
}

/* Removes /Key and its value (dict, array, indirect ref, or scalar) from raw dictionary bytes. */
void stripDictKey(QByteArray &dict, const QByteArray &key)
{
    const QByteArray needle = "/" + key;
    qsizetype pos = 0;
    while (true) {
        pos = dict.indexOf(needle, pos);
        if (pos < 0) break;
        const qsizetype afterKey = pos + needle.size();
        if (afterKey < dict.size() && !isPdfDelimiterOrSpace(dict[afterKey])) {
            pos = afterKey;
            continue;
        }
        qsizetype v = afterKey;
        while (v < dict.size() && (dict[v] == ' ' || dict[v] == '\t' || dict[v] == '\r' || dict[v] == '\n')) ++v;
        qsizetype endVal = -1;
        if (v + 1 < dict.size() && dict[v] == '<' && dict[v + 1] == '<') {
            endVal = balancedDictEnd(dict, v, dict.size());
        } else if (v < dict.size() && dict[v] == '[') {
            int bDepth = 0;
            int pDepth = 0;
            for (qsizetype k = v; k < dict.size(); ++k) {
                const char c = dict[k];
                if (pDepth > 0) {
                    if (c == '\\') { ++k; continue; }
                    if (c == '(') ++pDepth;
                    else if (c == ')') --pDepth;
                    continue;
                }
                if (c == '(') { ++pDepth; continue; }
                if (c == '[') ++bDepth;
                else if (c == ']') { --bDepth; if (bDepth == 0) { endVal = k + 1; break; } }
            }
        } else if (v < dict.size() && dict[v] == '(') {
            int pDepth = 0;
            for (qsizetype k = v; k < dict.size(); ++k) {
                const char c = dict[k];
                if (c == '\\') { ++k; continue; }
                if (c == '(') ++pDepth;
                else if (c == ')') { --pDepth; if (pDepth == 0) { endVal = k + 1; break; } }
            }
        } else if (v < dict.size() && dict[v] == '/') {
            endVal = v + 1;
            while (endVal < dict.size() && !isPdfDelimiterOrSpace(dict[endVal])) ++endVal;
        } else {
            const QByteArray tail = dict.mid(v, 64);
            const QRegularExpression refRe(QStringLiteral("\\A\\d+\\s+\\d+\\s+R\\b"));
            const QRegularExpressionMatch rm = refRe.match(QString::fromLatin1(tail));
            if (rm.hasMatch()) {
                endVal = v + rm.capturedEnd();
            } else {
                endVal = v;
                while (endVal < dict.size() && !isPdfDelimiterOrSpace(dict[endVal])) ++endVal;
            }
        }
        if (endVal < 0 || endVal <= pos) break;
        qsizetype removeEnd = endVal;
        if (removeEnd < dict.size() && dict[removeEnd] == '\r') ++removeEnd;
        if (removeEnd < dict.size() && dict[removeEnd] == '\n') ++removeEnd;
        dict.remove(pos, removeEnd - pos);
        /* pos unchanged so subsequent loop re-checks from same location */
    }
}

/* Finds value start position for /Key in dict, or -1 if not present. */
qsizetype findKeyValue(const QByteArray &dict, const QByteArray &key)
{
    const QByteArray needle = "/" + key;
    qsizetype pos = 0;
    while (true) {
        pos = dict.indexOf(needle, pos);
        if (pos < 0) return -1;
        const qsizetype afterKey = pos + needle.size();
        if (afterKey >= dict.size() || !isPdfDelimiterOrSpace(dict[afterKey])) { pos = afterKey; continue; }
        return skipSpace(dict, afterKey, dict.size());
    }
}

bool resolveSingleRef(const QByteArray &dict, const QByteArray &key, int &objNumOut, int &genOut)
{
    const qsizetype v = findKeyValue(dict, key);
    if (v < 0) return false;
    const QRegularExpression re(QStringLiteral("\\A(\\d+)\\s+(\\d+)\\s+R\\b"));
    const QRegularExpressionMatch m = re.match(QString::fromLatin1(dict.mid(v, 64)));
    if (!m.hasMatch()) return false;
    objNumOut = m.captured(1).toInt();
    genOut = m.captured(2).toInt();
    return objNumOut > 0;
}

struct XrefInfo
{
    QMap<int, QPair<qint64, int>> entries; // objNum -> (byteOffset, gen)
    QByteArray newestTrailerDict;
};

QByteArray readToken(const QByteArray &b, qsizetype &p)
{
    p = skipSpace(b, p, b.size());
    const qsizetype start = p;
    while (p < b.size() && !isPdfDelimiterOrSpace(b[p])) ++p;
    return b.mid(start, p - start);
}

bool parseClassicXrefChain(const QByteArray &orig, qint64 startXref, XrefInfo &out)
{
    qint64 pos = startXref;
    bool first = true;
    int guard = 0;
    while (pos > 0 && guard++ < 64) {
        qsizetype p = skipSpace(orig, static_cast<qsizetype>(pos), orig.size());
        if (orig.mid(p, 4) != "xref") return false;
        p += 4;
        bool gotTrailer = false;
        while (p < orig.size()) {
            const QByteArray t1 = readToken(orig, p);
            if (t1.isEmpty()) break;
            if (t1 == "trailer") {
                QByteArray tdict;
                if (extractBalancedDict(orig, p, qMin<qsizetype>(orig.size(), p + 65536), tdict)) {
                    if (first) out.newestTrailerDict = tdict;
                    int prevNum = 0;
                    const qsizetype prevVal = findKeyValue(tdict, QByteArrayLiteral("Prev"));
                    if (prevVal >= 0) {
                        const QByteArray numBytes = tdict.mid(prevVal, 32).trimmed();
                        QByteArray digits;
                        for (char c : numBytes) { if (c >= '0' && c <= '9') digits.append(c); else break; }
                        prevNum = digits.toInt();
                    }
                    pos = (prevNum > 0) ? prevNum : -1;
                    gotTrailer = true;
                    first = false;
                }
                break;
            }
            const QByteArray t2 = readToken(orig, p);
            bool ok1 = false, ok2 = false;
            const int startObj = t1.toInt(&ok1);
            const int countObjs = t2.toInt(&ok2);
            if (!ok1 || !ok2 || countObjs < 0 || countObjs > 1000000) return false;
            for (int k = 0; k < countObjs; ++k) {
                const QByteArray offTok = readToken(orig, p);
                const QByteArray genTok = readToken(orig, p);
                const QByteArray stTok = readToken(orig, p);
                bool okOff = false, okGen = false;
                const qint64 off = offTok.toLongLong(&okOff);
                const int gen = genTok.toInt(&okGen);
                const int objNum = startObj + k;
                if (okOff && okGen && objNum > 0 && stTok == "n" && off > 0) {
                    if (!out.entries.contains(objNum)) {
                        out.entries.insert(objNum, {off, gen});
                    }
                }
            }
        }
        if (!gotTrailer) return false;
    }
    return !out.entries.isEmpty();
}

bool readObjectDictAt(const QByteArray &orig, const XrefInfo &xref, int objNum, int expectedGen,
                      QByteArray &dictOut, int &genOut)
{
    if (!xref.entries.contains(objNum)) return false;
    const auto ent = xref.entries.value(objNum);
    const qsizetype off = ent.first;
    if (off <= 0 || off >= orig.size()) return false;
    const QByteArray head = orig.mid(off, 64);
    const QRegularExpression re(QStringLiteral("\\A(\\d+)\\s+(\\d+)\\s+obj\\b"));
    const QRegularExpressionMatch m = re.match(QString::fromLatin1(head));
    if (!m.hasMatch()) return false;
    const int foundNum = m.captured(1).toInt();
    const int foundGen = m.captured(2).toInt();
    if (foundNum != objNum) return false;
    Q_UNUSED(expectedGen);
    const qsizetype bodyStart = off + m.capturedEnd();
    const qsizetype endObjPos = orig.indexOf("endobj", bodyStart);
    if (endObjPos < 0) return false;
    if (!extractBalancedDict(orig, bodyStart, endObjPos, dictOut)) return false;
    genOut = foundGen;
    return true;
}

bool collectPageRefsInOrder(const QByteArray &orig, const XrefInfo &xref, int nodeNum, int nodeGen,
                            int depth, QList<QPair<int, int>> &outPages)
{
    if (depth > 16) return false;
    QByteArray dict;
    int gen = nodeGen;
    if (!readObjectDictAt(orig, xref, nodeNum, nodeGen, dict, gen)) return false;
    const qsizetype kidsVal = findKeyValue(dict, QByteArrayLiteral("Kids"));
    if (kidsVal >= 0) {
        QByteArray kidsArr;
        if (kidsVal < dict.size() && dict[kidsVal] == '[') {
            const qsizetype closeB = dict.indexOf(']', kidsVal + 1);
            if (closeB < 0) return false;
            kidsArr = dict.mid(kidsVal + 1, closeB - (kidsVal + 1));
        } else {
            int kObj = 0, kGen = 0;
            const QRegularExpression refRe0(QStringLiteral("\\A(\\d+)\\s+(\\d+)\\s+R\\b"));
            const QRegularExpressionMatch m0 = refRe0.match(QString::fromLatin1(dict.mid(kidsVal, 64)));
            if (m0.hasMatch()) {
                kObj = m0.captured(1).toInt();
                kGen = m0.captured(2).toInt();
                if (xref.entries.contains(kObj)) {
                    const qsizetype off = xref.entries.value(kObj).first;
                    const qsizetype openB = orig.indexOf('[', off);
                    const qsizetype closeB = (openB >= 0) ? orig.indexOf(']', openB + 1) : -1;
                    if (openB >= 0 && closeB > openB) {
                        kidsArr = orig.mid(openB + 1, closeB - (openB + 1));
                    }
                }
            }
            Q_UNUSED(kGen);
        }
        if (!kidsArr.isEmpty()) {
            const QRegularExpression refRe(QStringLiteral("(\\d+)\\s+(\\d+)\\s+R\\b"));
            QRegularExpressionMatchIterator it = refRe.globalMatch(QString::fromLatin1(kidsArr));
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                if (!collectPageRefsInOrder(orig, xref, m.captured(1).toInt(), m.captured(2).toInt(), depth + 1, outPages)) {
                    return false;
                }
            }
            return true;
        }
    }
    outPages.append({nodeNum, gen});
    return true;
}

QByteArray fmtRectArray(const QRectF &r)
{
    const double x0 = r.left();
    const double y0 = r.top();
    const double x1 = r.right();
    const double y1 = r.bottom();
    return QByteArrayLiteral("[ ") + QByteArray::number(x0, 'f', 3) + " " + QByteArray::number(y0, 'f', 3) + " "
        + QByteArray::number(x1, 'f', 3) + " " + QByteArray::number(y1, 'f', 3) + " ]";
}

struct UpdatedObj
{
    int num = 0;
    int gen = 0;
    QByteArray body;
};

} // namespace

namespace PdfPageBoxPatch
{

bool applyToFile(const QString &pdfPath,
                 const QList<QRectF> &mediaBoxesPt,
                 const QList<QRectF> &trimBoxesPt,
                 const QList<QRectF> &bleedBoxesPt,
                 bool rightToLeft,
                 QString *errorOut,
                 const QByteArray &outputIntentIcc,
                 const QString &outputIntentName,
                 int outputIntentChannels)
{
    QFile in(pdfPath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Cannot open PDF for box patching: %1").arg(pdfPath);
        return false;
    }
    const QByteArray orig = in.readAll();
    in.close();
    if (orig.size() < 64 || !orig.startsWith(QByteArrayLiteral("%PDF-"))) {
        if (errorOut) *errorOut = QStringLiteral("File is not a valid PDF.");
        return false;
    }

    const qsizetype sxPos = orig.lastIndexOf("startxref");
    if (sxPos < 0) {
        if (errorOut) *errorOut = QStringLiteral("PDF missing startxref.");
        return false;
    }
    const QByteArray sxTail = orig.mid(sxPos + 9, 64).trimmed();
    QByteArray sxDigits;
    for (char c : sxTail) { if (c >= '0' && c <= '9') sxDigits.append(c); else if (!sxDigits.isEmpty()) break; }
    qint64 oldStartXref = sxDigits.toLongLong();
    if (oldStartXref <= 0 || oldStartXref >= orig.size()) {
        if (errorOut) *errorOut = QStringLiteral("Invalid original startxref offset.");
        return false;
    }

    XrefInfo xref;
    if (!parseClassicXrefChain(orig, oldStartXref, xref)) {
        if (errorOut) *errorOut = QStringLiteral("PDF original xref table could not be parsed safely.");
        return false;
    }

    int rootNum = 0, rootGen = 0;
    resolveSingleRef(xref.newestTrailerDict, QByteArrayLiteral("Root"), rootNum, rootGen);

    QByteArray catDict;
    int catFoundGen = rootGen;
    QList<QPair<int, int>> pageRefs;
    if (rootNum > 0 && readObjectDictAt(orig, xref, rootNum, rootGen, catDict, catFoundGen)) {
        int pagesRootNum = 0, pagesRootGen = 0;
        if (resolveSingleRef(catDict, QByteArrayLiteral("Pages"), pagesRootNum, pagesRootGen)) {
            collectPageRefsInOrder(orig, xref, pagesRootNum, pagesRootGen, 0, pageRefs);
        }
    }

    /* Fallback: enumerate ONLY objects listed in xref (never raw byte scan into streams), in ascending offset order */
    if (pageRefs.isEmpty()) {
        QList<QPair<qint64, QPair<int, int>>> ordered;
        for (auto it = xref.entries.cbegin(); it != xref.entries.cend(); ++it) {
            ordered.append({it.value().first, {it.key(), it.value().second}});
        }
        std::sort(ordered.begin(), ordered.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        const QRegularExpression typePageRe(QStringLiteral("/Type\\s*/Page\\b"));
        for (const auto &item : ordered) {
            QByteArray d;
            int g = item.second.second;
            if (readObjectDictAt(orig, xref, item.second.first, g, d, g)) {
                if (typePageRe.match(QString::fromLatin1(d)).hasMatch()) {
                    pageRefs.append({item.second.first, g});
                } else if (typePageRe.match(QString::fromLatin1(d)).hasMatch() == false && d.contains("/Type") && d.contains("/Catalog")) {
                    if (rootNum <= 0) { rootNum = item.second.first; rootGen = g; catDict = d; catFoundGen = g; }
                }
            }
        }
    }

    if (pageRefs.isEmpty() || pageRefs.size() != mediaBoxesPt.size()
        || trimBoxesPt.size() != mediaBoxesPt.size() || bleedBoxesPt.size() != mediaBoxesPt.size()
        || rootNum <= 0) {
        if (errorOut) *errorOut = QStringLiteral("PDF page/root count mismatch (pages found %1 vs expected %2, root %3).")
            .arg(pageRefs.size()).arg(mediaBoxesPt.size()).arg(rootNum);
        return false;
    }
    if (catDict.isEmpty()) {
        if (!readObjectDictAt(orig, xref, rootNum, rootGen, catDict, catFoundGen)) {
            if (errorOut) *errorOut = QStringLiteral("Could not read Catalog object %1 via xref.").arg(rootNum);
            return false;
        }
    }

    QMap<int, UpdatedObj> updates;
    for (int i = 0; i < pageRefs.size(); ++i) {
        const int pnum = pageRefs[i].first;
        QByteArray d;
        int gen = pageRefs[i].second;
        if (!readObjectDictAt(orig, xref, pnum, gen, d, gen)) {
            if (errorOut) *errorOut = QStringLiteral("Could not read Page object %1 via xref.").arg(pnum);
            return false;
        }
        stripDictKey(d, QByteArrayLiteral("MediaBox"));
        stripDictKey(d, QByteArrayLiteral("TrimBox"));
        stripDictKey(d, QByteArrayLiteral("BleedBox"));
        const qsizetype closeIdx = d.lastIndexOf(">>");
        if (closeIdx < 0) continue;
        const QByteArray add = "\n/MediaBox " + fmtRectArray(mediaBoxesPt[i])
            + "\n/TrimBox " + fmtRectArray(trimBoxesPt[i])
            + "\n/BleedBox " + fmtRectArray(bleedBoxesPt[i]) + "\n";
        d = d.left(closeIdx) + add + d.mid(closeIdx);
        updates.insert(pnum, UpdatedObj{pnum, gen, d});
    }

    int nextFreeObjNum = 1;
    for (int n : xref.entries.keys()) nextFreeObjNum = qMax(nextFreeObjNum, n + 1);
    const qsizetype origSizeVal0 = findKeyValue(xref.newestTrailerDict, QByteArrayLiteral("Size"));
    if (origSizeVal0 >= 0) {
        const QByteArray numBytes = xref.newestTrailerDict.mid(origSizeVal0, 32).trimmed();
        QByteArray digits;
        for (char c : numBytes) { if (c >= '0' && c <= '9') digits.append(c); else break; }
        nextFreeObjNum = qMax(nextFreeObjNum, digits.toInt());
    }

    int iccStreamObjNum = 0;
    if (!outputIntentIcc.isEmpty()) {
        uLong srcLen = static_cast<uLong>(outputIntentIcc.size());
        uLongf dstLen = compressBound(srcLen);
        QByteArray flateBytes(static_cast<int>(dstLen), 0);
        if (compress2(reinterpret_cast<Bytef *>(flateBytes.data()), &dstLen,
                      reinterpret_cast<const Bytef *>(outputIntentIcc.constData()), srcLen,
                      Z_DEFAULT_COMPRESSION) == Z_OK) {
            flateBytes.resize(static_cast<int>(dstLen));
            iccStreamObjNum = nextFreeObjNum++;
            const int nCh = (outputIntentChannels == 1 || outputIntentChannels == 3 || outputIntentChannels == 4)
                ? outputIntentChannels : 4;
            QByteArray streamBody = "<< /N " + QByteArray::number(nCh)
                + " /Filter /FlateDecode /Length " + QByteArray::number(flateBytes.size())
                + " >>\nstream\n";
            streamBody.append(flateBytes);
            streamBody.append("\nendstream");
            updates.insert(iccStreamObjNum, UpdatedObj{iccStreamObjNum, 0, streamBody});
        }
    }

    {
        QByteArray cd = catDict;
        stripDictKey(cd, QByteArrayLiteral("ViewerPreferences"));
        if (iccStreamObjNum > 0) {
            stripDictKey(cd, QByteArrayLiteral("OutputIntents"));
        }
        const qsizetype closeIdx = cd.lastIndexOf(">>");
        if (closeIdx >= 0) {
            QByteArray vpAdd = QByteArray("\n/ViewerPreferences << /Direction /")
                + (rightToLeft ? QByteArray("R2L") : QByteArray("L2R")) + QByteArray(" >>\n");
            if (iccStreamObjNum > 0) {
                QString safeName = outputIntentName.trimmed().isEmpty()
                    ? QStringLiteral("Custom") : outputIntentName.trimmed();
                safeName.replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
                        .replace(QLatin1Char('('), QStringLiteral("\\("))
                        .replace(QLatin1Char(')'), QStringLiteral("\\)"));
                const QByteArray nameBytes = safeName.toLatin1();
                vpAdd += "/OutputIntents [ << /Type /OutputIntent /S /GTS_PDFX /OutputConditionIdentifier ("
                    + nameBytes + ") /Info (" + nameBytes + ") /DestOutputProfile "
                    + QByteArray::number(iccStreamObjNum) + " 0 R >> ]\n";
            }
            cd = cd.left(closeIdx) + vpAdd + cd.mid(closeIdx);
            updates.insert(rootNum, UpdatedObj{rootNum, catFoundGen, cd});
        }
    }

    QByteArray appended;
    if (!orig.endsWith('\n') && !orig.endsWith('\r')) {
        appended.append('\n');
    }
    QMap<int, QPair<qint64, int>> newOffsets;
    qint64 cursor = orig.size() + appended.size();
    for (auto it = updates.cbegin(); it != updates.cend(); ++it) {
        const UpdatedObj &o = it.value();
        newOffsets.insert(o.num, {cursor, o.gen});
        const QByteArray chunk = QByteArray::number(o.num) + " " + QByteArray::number(o.gen) + " obj\n" + o.body + "\nendobj\n";
        appended.append(chunk);
        cursor += chunk.size();
    }

    const qint64 xrefOffset = cursor;
    appended.append("xref\n");

    const QList<int> keys = newOffsets.keys();
    int i = 0;
    while (i < keys.size()) {
        const int start = keys[i];
        int end = start;
        int j = i + 1;
        while (j < keys.size() && keys[j] == end + 1) { end = keys[j]; ++j; }
        appended.append(QByteArray::number(start) + " " + QByteArray::number(end - start + 1) + "\n");
        for (int k = start; k <= end; ++k) {
            const auto entry = newOffsets.value(k);
            appended.append(QByteArray::number(entry.first).rightJustified(10, '0') + " "
                + QByteArray::number(entry.second).rightJustified(5, '0') + " n \n");
        }
        i = j;
    }

    int maxObjNum = 0;
    for (int n : xref.entries.keys()) maxObjNum = qMax(maxObjNum, n);
    for (int n : keys) maxObjNum = qMax(maxObjNum, n);
    const qsizetype sizeVal = findKeyValue(xref.newestTrailerDict, QByteArrayLiteral("Size"));
    int origSize = 0;
    if (sizeVal >= 0) {
        const QByteArray numBytes = xref.newestTrailerDict.mid(sizeVal, 32).trimmed();
        QByteArray digits;
        for (char c : numBytes) { if (c >= '0' && c <= '9') digits.append(c); else break; }
        origSize = digits.toInt();
    }
    const int newSize = qMax(qMax(origSize, maxObjNum + 1), rootNum + 1);

    appended.append("trailer\n<<\n/Size " + QByteArray::number(newSize)
        + "\n/Root " + QByteArray::number(rootNum) + " " + QByteArray::number(rootGen) + " R\n");

    int infoNum = 0, infoGen = 0;
    if (resolveSingleRef(xref.newestTrailerDict, QByteArrayLiteral("Info"), infoNum, infoGen)) {
        appended.append("/Info " + QByteArray::number(infoNum) + " " + QByteArray::number(infoGen) + " R\n");
    }
    const qsizetype idVal = findKeyValue(xref.newestTrailerDict, QByteArrayLiteral("ID"));
    if (idVal >= 0 && idVal < xref.newestTrailerDict.size() && xref.newestTrailerDict[idVal] == '[') {
        const qsizetype idClose = xref.newestTrailerDict.indexOf(']', idVal);
        if (idClose > idVal) {
            appended.append("/ID " + xref.newestTrailerDict.mid(idVal, idClose - idVal + 1) + "\n");
        }
    }
    appended.append("/Prev " + QByteArray::number(oldStartXref) + "\n>>\nstartxref\n"
        + QByteArray::number(xrefOffset) + "\n%%EOF\n");

    QSaveFile out(pdfPath);
    if (!out.open(QIODevice::WriteOnly)
        || out.write(orig) != orig.size()
        || out.write(appended) != appended.size()
        || !out.commit()) {
        if (errorOut) *errorOut = QStringLiteral("Failed writing incremental PDF update to %1.").arg(pdfPath);
        return false;
    }
    return true;
}

}
