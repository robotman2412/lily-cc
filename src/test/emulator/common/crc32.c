
#include "polyfill.h"

// CRC-32/ISO-HDLC, reflected polynomial.
unsigned crc32(unsigned char *bytes, int length) {
    unsigned crc = 0xffffffffu;
    for (int i = 0; i < length; i++) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; bit++) {
            unsigned mask = -(crc & 1u);
            unsigned tmp  = (0xedb88320u & mask);
            unsigned next = (crc >> 1) ^ tmp;
            printf("Iteration %d bit %d: 0x%08x 0x%08x 0x%08x 0x%08x\n", i, bit, mask, crc, tmp, next);
            crc = next;
        }
        printf("Iteration %d: 0x%08x\n", i, ~crc);
    }
    return ~crc;
}

int main(void) {
    unsigned char blob[16];
    blob[0]  = 0x00;
    blob[1]  = 0xff;
    blob[2]  = 0x80;
    blob[3]  = 0x01;
    blob[4]  = 0x55;
    blob[5]  = 0xaa;
    blob[6]  = 0x7f;
    blob[7]  = 0xfe;
    blob[8]  = 0x10;
    blob[9]  = 0x00;
    blob[10] = 0x42;
    blob[11] = 0xc3;
    blob[12] = 0x19;
    blob[13] = 0x88;
    blob[14] = 0xde;
    blob[15] = 0xad;
    if (crc32(blob, 0) != 0)
        return 1;
    // Expected value computed independently with zlib.crc32.
    unsigned crc = crc32(blob, 16);
    if (crc != 0xa504f0dbu) {
        printf("CRC32 error: 0x%08x\n", crc);
        return 2;
    }
    return 0;
}
