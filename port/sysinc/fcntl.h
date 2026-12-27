#pragma once
#define O_RDONLY 1
#define O_WRONLY 2
#define O_RDWR   3
#define O_NOWAIT 4
#define O_CREAT  0x200
int open(); int close(); int lseek(); int read(); int write(); int format(); int erase();
