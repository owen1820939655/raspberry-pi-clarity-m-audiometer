#include <termios.h>
#include <sys/ioctl.h>
#include <IOKit/serial/ioss.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
static inline int meter_open(const char *path, int simulation) {
    int fd = open(path, O_RDWR|O_NOCTTY|O_NONBLOCK|O_CLOEXEC);
    if(fd < 0) return -1;
    struct termios t;
    speed_t rate=460800;
    if((!simulation && ioctl(fd,TIOCEXCL)<0) || tcgetattr(fd,&t)<0) goto fail;
    cfmakeraw(&t);
    t.c_cflag &= ~(CSIZE | CSTOPB | PARENB | CRTSCTS | CDTR_IFLOW | CDSR_OFLOW | CCAR_OFLOW);
    t.c_cflag |= CLOCAL | CREAD | CS8;
    t.c_cc[VMIN]=0; t.c_cc[VTIME]=0;
    if(cfsetspeed(&t,B115200)<0 || tcsetattr(fd,TCSANOW,&t)<0 ||
       (!simulation && ioctl(fd,IOSSIOSPEED,&rate)<0)) goto fail;
    tcflush(fd,TCIFLUSH);
    return fd;
fail: {
    int e=errno; close(fd); errno=e; return -1;
}}
static inline int meter_present(int fd, const char *path) {
    struct stat a,b;
    return !fstat(fd,&a) && !stat(path,&b) && a.st_rdev==b.st_rdev && a.st_ino==b.st_ino;
}
