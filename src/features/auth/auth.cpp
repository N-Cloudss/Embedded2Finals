#include "auth.h"
#include "../../config/config.h"
#include <string.h>

bool auth_checkPin(const char* pin) {
  return strcmp(pin, MASTER_PIN) == 0;
}
