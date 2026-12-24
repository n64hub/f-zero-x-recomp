// The Expansion Kit's audio reads what it plays off the disk through a buffer of one disk block (D_806F2348: the block's
// LBA and where it is), and its two ways of reading share it. A load the audio thread does a step of each audio frame
// (AudioLoad_ProcessAsyncLoadDiskDrive) asks for a block in one frame and copies out of the buffer in a later one. A
// load it waits for (AudioLoad_DiskDrive, which a sequence that starts uses for its font) can come in between: then
// the buffer has another block when the first load copies from it, or the second finds its block's LBA in the buffer
// before the block is there. Either way a sound font is made of the wrong bytes, and AudioLoad_RelocateFont follows its
// pointers out of RDRAM. It happens as the Kit starts, with its first fonts and its first sequence, when the disk's
// reads and the audio frames fall that way.
//
// So the load that waits has a buffer of its own here. It is the decomp's function otherwise.

#include "../patches.h"
#include "src/audio/disk/lib/audio.h"

#define AudioLoad_DiskDrive ek_AudioLoad_DiskDrive
#define AudioLoad_ReadWriteDisk ek_AudioLoad_ReadWriteDisk
#define AudioLoad_LbaToBlockSize ek_AudioLoad_LbaToBlockSize
#define D_806F2328 ek_D_806F2328
#define bcopy ek_bcopy

// The largest block's bytes (BLK_SIZE_ZONE0), rounded up as the game's own buffer is.
#define SYNC_BLOCK_SIZE 0x4D10

extern OSMesgQueue D_806F2328;

s32 AudioLoad_ReadWriteDisk(LEOCmd* cmdBlock, s32 direction, u32 lba, void* ptr, u32 nLbas, OSMesgQueue* mq,
                            bool usingLbaVaddrPair);
s32 AudioLoad_LbaToBlockSize(s32 lba);
void bcopy(const void* src, void* dst, size_t size);

static u8 sSyncBlock[SYNC_BLOCK_SIZE] __attribute__((aligned(16)));
static LbaVaddrPair sSyncBlockPair = { -1, 0 };

RECOMP_PATCH void AudioLoad_DiskDrive(s32 lba, uintptr_t devAddr, u8* ramAddr, s32 totalSize) {
    LEOCmd cmdBlock;
    s32 blockSize;
    s32 size;
    u8* endRamAddr;
    s32 nLbas;
    s32 nextLba;
    s32 finalLba;

    // @recomp This function's own buffer, for D_806F2348 throughout.
    sSyncBlockPair.vAddr = (s32) sSyncBlock;

    AudioLoad_ReadWriteDisk(&cmdBlock, OS_READ, lba, &sSyncBlockPair, 1, &D_806F2328, true);
    osRecvMesg(&D_806F2328, NULL, OS_MESG_BLOCK);
    size = AudioLoad_LbaToBlockSize(lba) - devAddr;
    if (totalSize < size) {
        size = totalSize;
    }
    bcopy(sSyncBlock + devAddr, ramAddr, size);
    totalSize -= size;
    finalLba = lba + 1;
    ramAddr += size;
    if (totalSize == 0) {
        return;
    }
    nLbas = 0;
    nextLba = finalLba;
    endRamAddr = ramAddr;
    while (true) {
        blockSize = AudioLoad_LbaToBlockSize(finalLba);
        if (totalSize < blockSize) {
            break;
        }
        finalLba++;
        totalSize -= blockSize;
        endRamAddr += blockSize;
        nLbas++;
    }

    if (nLbas != 0) {
        AudioLoad_ReadWriteDisk(&cmdBlock, OS_READ, nextLba, ramAddr, nLbas, &D_806F2328, false);
        osRecvMesg(&D_806F2328, NULL, OS_MESG_BLOCK);
    }

    if (totalSize != 0) {
        AudioLoad_ReadWriteDisk(&cmdBlock, OS_READ, finalLba, &sSyncBlockPair, 1, &D_806F2328, true);
        osRecvMesg(&D_806F2328, NULL, OS_MESG_BLOCK);
        bcopy(sSyncBlock, endRamAddr, totalSize);
    }
}
