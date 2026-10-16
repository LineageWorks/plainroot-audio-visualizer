#pragma once

#include <plainroot/i18n/i18n.h>

#define _(message) \
  plainroot_i18n_gettext_v1("plainroot-audio-visualizer-test", message)
