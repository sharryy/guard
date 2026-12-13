#include "../libguard/guard.h"
#include <stdio.h>

int main(void) {
  GUARD_ENTER();
  guard_register_edge(printf, (void*)0xaabc1245);
  GUARD_RETURN(1);
}
