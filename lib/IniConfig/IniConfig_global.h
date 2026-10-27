#ifndef INICONFIG_GLOBAL_H
#define INICONFIG_GLOBAL_H

#include <QtCore/qglobal.h>

#if defined(INICONFIG_LIBRARY)
#  if defined(INICONFIG_LIBRARY)
#    define INICONFIG_EXPORT
#  else
#    define INICONFIG_EXPORT Q_DECL_EXPORT
#  endif
#else
#  if defined(INICONFIG_STATIC)
#    define MYCUSTOMWIDGET_EXPORT
#  else
#    define INICONFIG_EXPORT Q_DECL_IMPORT
#  endif
#endif

#endif
