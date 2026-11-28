#ifndef SML_WINDOW_TITLE_H
#define SML_WINDOW_TITLE_H

#if defined(SML2) && !defined(SML_MONO)
#define SML_WINDOW_TITLE "Super Mario Land 2 DX Recomp"
#elif defined(SML2)
#define SML_WINDOW_TITLE "Super Mario Land 2 Recomp"
#elif defined(SML_MONO)
#define SML_WINDOW_TITLE "Super Mario Land Recomp"
#else
#define SML_WINDOW_TITLE "Super Mario Land DX Recomp"
#endif
#define SML_WIDEN_IMPL(text) L##text
#define SML_WIDEN(text) SML_WIDEN_IMPL(text)
#define SML_WINDOW_TITLE_W SML_WIDEN(SML_WINDOW_TITLE)

#endif
