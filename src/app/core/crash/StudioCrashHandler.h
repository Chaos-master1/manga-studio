#pragma once

#include <QString>

namespace StudioCrashHandler
{

void install();
bool hasPendingCrash();
void clearPendingCrash();
QString crashDumpsRootPath();

}
