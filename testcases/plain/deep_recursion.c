
int f(int n) {
  if (n == 0) {
    return 1;
  }

  return f(n - 1);
}

int main(void) {
  // page_size = 4096
  // ret-addr = 8 bytes
  // ret-addrs per page = 512
  // no. of pages = 64
  // ret-addrs for overflowing = 64 * 512 = 32768
  // so theoretically, it has to be greater than 32,768
  f(1000000);
  return 1;
}
