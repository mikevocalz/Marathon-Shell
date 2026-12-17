#include <zlib.h>
#include <zstd/zstd.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
struct payload {
 const char *file, *name;
 size_t packed, size;
 unsigned long packed_crc, crc;
};
static const struct payload payloads[] = {
#include "net.h"
};

static int expand(const struct payload *item) {
 int fd=open(item->file,O_RDONLY), out=-1, ok=0;
 struct stat st;
 void *src=MAP_FAILED, *dst=MAP_FAILED;
 if(fd<0 || fstat(fd,&st) || st.st_size!=(off_t)item->packed) goto done;
 src=mmap(NULL,item->packed,PROT_READ,MAP_PRIVATE,fd,0);
 if(src==MAP_FAILED || crc32(0,src,item->packed)!=item->packed_crc ||
    ZSTD_findFrameCompressedSize(src,item->packed)!=item->packed ||
    ZSTD_getFrameContentSize(src,item->packed)!=item->size) goto done;
 out=shm_open(item->name,O_CREAT|O_EXCL|O_RDWR,0700);
 if(out<0 || ftruncate(out,item->size)) goto done;
 dst=mmap(NULL,item->size,PROT_READ|PROT_WRITE,MAP_SHARED,out,0);
 if(dst==MAP_FAILED || ZSTD_decompress(dst,item->size,src,item->packed)!=item->size ||
    crc32(0,dst,item->size)!=item->crc) goto done;
 ok=1;
done:
 if(dst!=MAP_FAILED) munmap(dst,item->size);
 if(src!=MAP_FAILED) munmap(src,item->packed);
 if(fd>=0) close(fd);
 if(out>=0) {
  close(out);
  if(!ok) shm_unlink(item->name);
 }
 if(!ok) fprintf(stderr,"Cannot expand %s\n",item->file);
 return ok;
}

int main(void) {
 for(size_t i=0; i<sizeof payloads/sizeof *payloads; i++)
   if(!expand(payloads+i)) {
    /* Roll back only names this process created, never a pre-existing
     * object that caused O_EXCL to fail. */
    while(i) shm_unlink(payloads[--i].name);
    return 1;
  }
 return 0;
}
