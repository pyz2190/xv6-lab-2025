#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"

static int
isseparator(char c)
{
  return strchr(" -\r\t\n./,", c) != 0;
}

static void
sixfive(int fd)
{
  char number[512];
  int length = 0;
  int remainder = 0;
  int candidate = 0;
  int boundary = 1;
  char c;
  int n;

  while((n = read(fd, &c, 1)) == 1){
    if(c >= '0' && c <= '9'){
      if(length == 0){
        candidate = boundary;
        remainder = 0;
      }
      if(length < sizeof(number) - 1)
        number[length] = c;
      else
        candidate = 0;
      length++;
      remainder = (remainder * 10 + c - '0') % 30;
      boundary = 0;
      continue;
    }

    if(length > 0){
      if(candidate && isseparator(c) &&
         (remainder % 5 == 0 || remainder % 6 == 0)){
        number[length] = 0;
        printf("%d\n", atoi(number));
      }
      length = 0;
    }
    boundary = isseparator(c);
  }

  if(n < 0){
    fprintf(2, "sixfive: read error\n");
    exit(1);
  }

  if(length > 0 && candidate &&
     (remainder % 5 == 0 || remainder % 6 == 0)){
    number[length] = 0;
    printf("%d\n", atoi(number));
  }
}

int
main(int argc, char *argv[])
{
  int fd;

  if(argc < 2){
    fprintf(2, "Usage: sixfive file...\n");
    exit(1);
  }

  for(int i = 1; i < argc; i++){
    if((fd = open(argv[i], O_RDONLY)) < 0){
      fprintf(2, "sixfive: cannot open %s\n", argv[i]);
      exit(1);
    }
    sixfive(fd);
    close(fd);
  }
  exit(0);
}
