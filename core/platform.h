#pragma once

// Point unique de détection de la plateforme et des capacités compilées.
// Les macros CDP_* valent toujours 0 ou 1 : les tester avec #if (jamais #ifdef).

#if defined(_WIN32)
  #define CDP_OS_WINDOWS 1
  #define CDP_OS_LINUX   0
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
#elif defined(__linux__)
  #define CDP_OS_WINDOWS 0
  #define CDP_OS_LINUX   1
#else
  #error "Plateforme non supportee"
#endif

// Capacités optionnelles (CMake les définit à 1 lorsqu'elles sont actives)
#ifndef CDP_HAS_BLUEZ
  #define CDP_HAS_BLUEZ 0
#endif
#ifndef CDP_HAS_GPIOD
  #define CDP_HAS_GPIOD 0
#endif
#ifndef CDP_HAS_LIBDISCID
  #define CDP_HAS_LIBDISCID 0
#endif

// Backends CD et audio : valeur par défaut selon le système
#ifndef CDP_CD_LIBCDIO
  #define CDP_CD_LIBCDIO CDP_OS_LINUX
#endif
#ifndef CDP_CD_WIN32
  #define CDP_CD_WIN32 CDP_OS_WINDOWS
#endif
#ifndef CDP_AUDIO_ALSA
  #define CDP_AUDIO_ALSA CDP_OS_LINUX
#endif
#ifndef CDP_AUDIO_MINIAUDIO
  #define CDP_AUDIO_MINIAUDIO CDP_OS_WINDOWS
#endif

#if (CDP_CD_LIBCDIO + CDP_CD_WIN32) != 1
  #error "Exactement un backend CD doit etre actif"
#endif
#if (CDP_AUDIO_ALSA + CDP_AUDIO_MINIAUDIO) != 1
  #error "Exactement un backend audio doit etre actif"
#endif

// Compatibilité avec le code existant
#if CDP_HAS_GPIOD && !defined(HAVE_GPIOD)
  #define HAVE_GPIOD 1
#endif
