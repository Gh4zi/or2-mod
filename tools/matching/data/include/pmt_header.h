#ifndef OR2_PMT_HEADER_H
#define OR2_PMT_HEADER_H

// One asynchronous read fills both lengths at 0x95a540 and 0x95a544.
struct PmtFileHeader
{
    unsigned int systemSize;
    unsigned int dataSize;
};

typedef char PmtFileHeaderSizeCheck[sizeof(PmtFileHeader) == 8 ? 1 : -1];

#endif
