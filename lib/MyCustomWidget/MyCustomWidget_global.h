#ifndef MYCUSTOMWIDGET_GLOBAL_H
#define MYCUSTOMWIDGET_GLOBAL_H

#include <QtCore/qglobal.h>

#if defined(MYCUSTOMWIDGET_LIBRARY)
#  if defined(MYCUSTOMWIDGET_STATIC)
#    define MYCUSTOMWIDGET_EXPORT
#  else
#    define MYCUSTOMWIDGET_EXPORT Q_DECL_EXPORT
#  endif
#else
#  if defined(MYCUSTOMWIDGET_STATIC)
#    define MYCUSTOMWIDGET_EXPORT
#  else
#    define MYCUSTOMWIDGET_EXPORT Q_DECL_IMPORT
#  endif
#endif

#endif
