#ifndef SML_WINDOW_TITLE_H
#define SML_WINDOW_TITLE_H

#ifdef SML_MONO
#define SML_WINDOW_TITLE "Super Mario Land Recomp"
#else
#define SML_WINDOW_TITLE "Super Mario Land DX Recomp"
#endif
#define SML_WIDEN_IMPL(text) L##text
#define SML_WIDEN(text) SML_WIDEN_IMPL(text)
#define SML_WINDOW_TITLE_W SML_WIDEN(SML_WINDOW_TITLE)

#endif
