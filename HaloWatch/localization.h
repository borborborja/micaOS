#pragma once

#include <atomic>
#include <stdint.h>

enum class WatchLanguage : uint8_t { English, Spanish, Catalan, Italian, Count };

struct LocalText {
  const char *en;
  const char *es;
  const char *ca;
  const char *it;
  constexpr LocalText(const char *a, const char *b, const char *c, const char *d)
    : en(a), es(b), ca(c), it(d) {}
};

inline std::atomic<WatchLanguage> watch_selected_language{WatchLanguage::English};

static inline WatchLanguage watch_language() {
  return watch_selected_language.load(std::memory_order_relaxed);
}

static inline void watch_set_language(WatchLanguage language) {
  watch_selected_language.store(language, std::memory_order_relaxed);
}

static inline const char *tr(const LocalText &text) {
  switch (watch_language()) {
    case WatchLanguage::Spanish: return text.es;
    case WatchLanguage::Catalan: return text.ca;
    case WatchLanguage::Italian: return text.it;
    default: return text.en;
  }
}

static inline const char *watch_language_code() { return tr({"en", "es", "ca", "it"}); }
static inline const char *watch_language_name() { return tr({"English", "Castellano", "Català", "Italiano"}); }

static inline bool watch_uses_24h() { return watch_language() != WatchLanguage::English; }
static inline int watch_hour(int hour) { return watch_uses_24h() ? hour : (hour + 11) % 12 + 1; }

static constexpr LocalText UI_SETTINGS{"Settings", "Ajustes", "Ajustos", "Impostazioni"};
static constexpr LocalText UI_DISPLAY{"Display", "Pantalla", "Pantalla", "Schermo"};
static constexpr LocalText UI_BRIGHTNESS{"Brightness", "Brillo", "Brillantor", "Luminosità"};
static constexpr LocalText UI_BATTERY{"Battery", "Batería", "Bateria", "Batteria"};
static constexpr LocalText UI_LANGUAGE{"Language", "Idioma", "Idioma", "Lingua"};
