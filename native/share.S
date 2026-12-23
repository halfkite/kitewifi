.section .rdata,"dr"
.globl share_start
.globl share_end
#ifndef KWSHARE_HASH
#error Missing sharing helper digest
#endif
#define STRINGIFY_INNER(x) #x
#define STRINGIFY(x) STRINGIFY_INNER(x)
.ascii STRINGIFY(KWSHARE_HASH)
share_start:
.incbin "kwshare.lzms"
share_end:
