#include "../libguard/guard.h"

int f(int n) {
  GUARD_ENTER();
  if (n == 0) {
    GUARD_RETURN(1);
  }

  GUARD_RETURN(f(n - 1));
}

int main(void) {
  // page_size = 4096
  // ret-addr = 8 bytes
  // ret-addrs per page = 512
  // no. of pages = 64
  // ret-addrs for overflowing = 64 * 512 = 32768
  // so theoretically, it has to be greater than 32,768
  GUARD_ENTER();
  f(1000000);
  GUARD_RETURN(1);
}
