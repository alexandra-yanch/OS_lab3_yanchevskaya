#include <fcntl.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>


typedef struct {
  int number;
  int stop;
} SharedData;

int main(void) {
  char filename[64];
  char shm_name[64];
  char ready_name[64];
  char done_name[64];
  char buffer[64];

  if (fgets(filename, sizeof(filename), stdin) == NULL)
    return 1;

  filename[strcspn(filename, "\n")] = '\0';

  snprintf(shm_name, sizeof(shm_name), "/shm_%d", getpid());
  snprintf(ready_name, sizeof(ready_name), "/ready_%d", getpid());
  snprintf(done_name, sizeof(done_name), "/done_%d", getpid());

  int fd = shm_open(shm_name, O_CREAT | O_EXCL | O_RDWR, 0600);
  if (fd == -1) {
    perror("shm_open");
    return 1;
  }

  if (ftruncate(fd, sizeof(SharedData)) == -1) {
    perror("ftruncate");
    close(fd);
    shm_unlink(shm_name);
    return 1;
  }

  SharedData *data =
      mmap(NULL, sizeof(SharedData), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);

  if (data == MAP_FAILED) {
    perror("mmap");
    shm_unlink(shm_name);
    return 1;
  }

  sem_t *ready = sem_open(ready_name, O_CREAT | O_EXCL, 0600, 0);
  sem_t *done = sem_open(done_name, O_CREAT | O_EXCL, 0600, 0);

  if (ready == SEM_FAILED || done == SEM_FAILED) {
    perror("sem_open");
    if (ready != SEM_FAILED) {
      sem_close(ready);
      sem_unlink(ready_name);
    }
    if (done != SEM_FAILED) {
      sem_close(done);
      sem_unlink(done_name);
    }
    munmap(data, sizeof(SharedData));
    shm_unlink(shm_name);
    return 1;
  }

  pid_t pid = fork();

  if (pid == -1) {
    perror("fork");
    return 1;
  }

  if (pid == 0) {
    char *args[] = {"./child", filename, shm_name, ready_name, done_name, NULL};

    execv("./child", args);
    perror("execv");
    _exit(1);
  }

  int running = 1;

  while (running) {
    if (fgets(buffer, sizeof(buffer), stdin) == NULL)
      break;

    char *end;
    long number = strtol(buffer, &end, 10);

    if (end == buffer || (*end != '\n' && *end != '\0')) {
      printf("Invalid number\n");
      continue;
    }

    data->number = (int)number;

    if (sem_post(ready) == -1) {
      perror("sem_post");
      break;
    }

    if (sem_wait(done) == -1) {
      perror("sem_wait");
      break;
    }

    if (data->stop)
      running = 0;
  }

  if (!running) {
    waitpid(pid, NULL, 0);
  } else {
    data->stop = 1;
    sem_post(ready);
    waitpid(pid, NULL, 0);
  }

  munmap(data, sizeof(SharedData));

  sem_close(ready);
  sem_close(done);
  sem_unlink(ready_name);
  sem_unlink(done_name);
  shm_unlink(shm_name);

  return 0;
}