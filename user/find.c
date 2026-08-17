#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fs.h"
#include "kernel/fcntl.h"
#include "kernel/param.h"
#include "user/user.h"

static char *
basename(char *path)
{
  char *p;

  for(p = path + strlen(path); p > path && p[-1] != '/'; p--)
    ;
  return p;
}

static void
found(char *path, char **command, int command_argc)
{
  char *args[MAXARG];

  if(command == 0){
    printf("%s\n", path);
    return;
  }

  if(command_argc + 2 > MAXARG){
    fprintf(2, "find: too many exec arguments\n");
    return;
  }

  for(int i = 0; i < command_argc; i++)
    args[i] = command[i];
  args[command_argc] = path;
  args[command_argc + 1] = 0;

  int pid = fork();
  if(pid < 0){
    fprintf(2, "find: fork failed\n");
    return;
  }
  if(pid == 0){
    exec(args[0], args);
    fprintf(2, "find: exec %s failed\n", args[0]);
    exit(1);
  }
  wait(0);
}

static void
find(char *path, char *name, char **command, int command_argc)
{
  char buf[512], *p;
  struct dirent de;
  struct stat st;
  int fd;

  if(stat(path, &st) < 0){
    fprintf(2, "find: cannot stat %s\n", path);
    return;
  }

  if(strcmp(basename(path), name) == 0)
    found(path, command, command_argc);

  if(st.type != T_DIR)
    return;

  if((fd = open(path, O_RDONLY)) < 0){
    fprintf(2, "find: cannot open %s\n", path);
    return;
  }

  if(strlen(path) + 1 + DIRSIZ + 1 > sizeof(buf)){
    fprintf(2, "find: path too long\n");
    close(fd);
    return;
  }

  strcpy(buf, path);
  p = buf + strlen(buf);
  *p++ = '/';
  while(read(fd, &de, sizeof(de)) == sizeof(de)){
    if(de.inum == 0)
      continue;
    memmove(p, de.name, DIRSIZ);
    p[DIRSIZ] = 0;
    if(strcmp(p, ".") == 0 || strcmp(p, "..") == 0)
      continue;
    find(buf, name, command, command_argc);
  }
  close(fd);
}

int
main(int argc, char *argv[])
{
  char **command = 0;
  int command_argc = 0;

  if(argc < 3){
    fprintf(2, "Usage: find path name [-exec command ...]\n");
    exit(1);
  }

  if(argc > 3){
    if(strcmp(argv[3], "-exec") != 0 || argc < 5){
      fprintf(2, "find: invalid arguments\n");
      exit(1);
    }
    command = &argv[4];
    command_argc = argc - 4;
  }

  find(argv[1], argv[2], command, command_argc);
  exit(0);
}
