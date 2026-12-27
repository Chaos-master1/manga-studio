#pragma once
#ifndef LIBMYPAINT_WINDOWS_CONFIG_H
#define LIBMYPAINT_WINDOWS_CONFIG_H

#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define MYPAINT_CONFIG_USE_GLIB 0
#define HAVE_STRDUP 1
#define PACKAGE "libmypaint"
#define VERSION "2.0.0"

/* Pure-C zero-dependency build: JSON .myb loading is handled by Qt QJsonDocument in MyPaintBrushEngine.cpp */
#ifndef HAVE_JSON_C
#define HAVE_JSON_C 0
#endif

#ifdef _MSC_VER
#pragma warning(disable: 4244 4305 4018 4100 4101 4189 4996 4267 4456 4457)
#ifndef strdup
#define strdup _strdup
#endif
#ifndef inline
#define inline __inline
#endif
#endif

#endif /* LIBMYPAINT_WINDOWS_CONFIG_H */
