#include <fcntl.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>


typedef struct {
  int number;
  int stop;
} SharedData;

int is_prime(int num) {
  if (num < 2)
    return 0;

  for (int i = 2; i <= num / i; i++) {
    if (num % i == 0)
      return 0;
  }

  return 1;
}

int main(int argc, char **argv) {
  if (argc != 5)
    return 1;

  int file = open(argv[1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (file == -1) {
    perror("open");
    return 1;
  }

  int fd = shm_open(argv[2], O_RDWR, 0600);
  if (fd == -1) {
    perror("shm_open");
    close(file);
    return 1;
  }

  SharedData *data =
      mmap(NULL, sizeof(SharedData), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);

  if (data == MAP_FAILED) {
    perror("mmap");
    close(file);
    return 1;
  }

  sem_t *ready = sem_open(argv[3], 0);
  sem_t *done = sem_open(argv[4], 0);

  if (ready == SEM_FAILED || done == SEM_FAILED) {
    perror("sem_open");
    close(file);
    munmap(data, sizeof(SharedData));
    return 1;
  }

  while (1) {
    if (sem_wait(ready) == -1) {
      perror("sem_wait");
      break;
    }

    int num = data->number;

    if (data->stop || num < 0 || is_prime(num)) {
      data->stop = 1;
      sem_post(done);
      break;
    }

    if (num > 1) {
      char buffer[32];
      int length = snprintf(buffer, sizeof(buffer), "%d\n", num);

      if (write(file, buffer, length) == -1) {
        perror("write");
        data->stop = 1;
        sem_post(done);
        break;
      }
    }

    data->stop = 0;
    sem_post(done);
  }

  sem_close(ready);
  sem_close(done);
  munmap(data, sizeof(SharedData));
  close(file);

  return 0;
}