#include "../libguard/guard.h"
#include "attack.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

struct widget {
  char name[16];
  void (*on_click)(void);
};

void win(void) {
  printf("hijacked: win() ran\n");
  _exit(HIJACKED_STATUS);
}

void hello(void) {
  printf("child: valid indirect call works\n");
  fflush(stdout); // abort() below would drop buffered output
}

void greet(void) {
  struct widget wg;
  wg.on_click = hello;

  GUARD_ICALL(wg.on_click)(); // valid target: must still work after fork

  void *target = attacker_lookup("win");
  memcpy(wg.name, &target, sizeof target);
  memcpy(&wg.on_click, &target, sizeof target);

  GUARD_ICALL(wg.on_click)(); // <-- Should Abort in Guard!
}

int main(void) {
  GUARD_ENTER();
  guard_register(hello);
  guard_seal();

  pid_t pid = fork();

  if (pid < 0) {
    perror("fork");
    return -1;
  } else if (pid == 0) {
    greet();
    exit(EXIT_SUCCESS);
  } else {
    int status;

    pid_t w = waitpid(pid, &status, 0);

    if (w == -1) {
      perror("waitpid");
      return -1;
    }

    if (WIFEXITED(status)) {
      exit(WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
      int sig = WTERMSIG(status);
      raise(sig);
      exit(128 + sig);
    }
  }
}
