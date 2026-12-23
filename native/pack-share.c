/* Build-time packer. Store SHA-256 followed by a Windows LZMS buffer.
   The buffer format includes the original size and block boundaries. */
#include <windows.h>
#include <compressapi.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    FILE *src = fopen("kwshare.exe", "rb");
    if (!src || fseek(src, 0, SEEK_END)) return 1;
    long size = ftell(src);
    if (size <= 0 || fseek(src, 0, SEEK_SET)) return 1;
    BYTE *raw = malloc(size);
    if (!raw || fread(raw, 1, size, src) != (size_t)size) return 1;
    fclose(src);

    BYTE digest[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE,NULL,0,raw,size,digest,sizeof digest)) return 2;
    COMPRESSOR_HANDLE encoder;
    SIZE_T capacity = 0, written = 0;
    if (!CreateCompressor(COMPRESS_ALGORITHM_LZMS,NULL,&encoder)) return 3;
    if (Compress(encoder,raw,size,NULL,0,&capacity) || GetLastError()!=ERROR_INSUFFICIENT_BUFFER) return 3;
    BYTE *packed = malloc(capacity);
    if (!packed || !Compress(encoder,raw,size,packed,capacity,&written)) return 3;
    CloseCompressor(encoder);

    DECOMPRESSOR_HANDLE decoder;
    SIZE_T n = 0;
    BYTE *check = malloc(size);
    if (!check || !CreateDecompressor(COMPRESS_ALGORITHM_LZMS,NULL,&decoder)) return 4;
    if (!Decompress(decoder,packed,written,check,size,&n) ||
        n!=(size_t)size || memcmp(check,raw,n)!=0) return 4;
    CloseDecompressor(decoder);
    FILE *dst = fopen("kwshare.lzms","wb");
    if (!dst || fwrite(digest,1,sizeof digest,dst)!=sizeof digest ||
        fwrite(packed,1,written,dst)!=written || fclose(dst)) return 5;
    printf("kwshare: %ld -> %zu bytes (verified)\n",size,written+sizeof digest);
    free(raw); free(packed); free(check);
    return 0;
}
