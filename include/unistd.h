#ifndef _UNISTD_H
#define _UNISTD_H

#include <stddef.h>

#define R_OK 4

char *getcwd(char *buf, size_t size);
int access(const char *path, int mode);

#endif
