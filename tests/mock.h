#ifndef CIFCORE_TEST_MOCK_H
#define CIFCORE_TEST_MOCK_H

/* Build tests/mock.c with tests/mock.def as mockdrivers.dll.
   Define CIF_MOCK_GLIDE when compiling mock.c for the 640x480 Glide tests.
   Default: 400x300. Both modes export the same MockCounters as counters.
   Compile device.c with CIF_TEST_DRIVERS and include this header in the test. */
#ifdef CIF_MOCK_GLIDE
enum { MOCK_WIDTH=640, MOCK_HEIGHT=480 };
#else
enum { MOCK_WIDTH=400, MOCK_HEIGHT=300 };
#endif
enum { MOCK_TRIANGLE, MOCK_PICTURES, MOCK_ARCHIVE };
enum { BLIT_NORMAL, BLIT_LOST, BLIT_UNSUPPORTED, BLIT_NO_HARDWARE };
typedef struct {
    int flips, objects, failInit, lost, restores, failDraw, ends, draws;
    int fixture, uploads, releases;
    int rejectVQ, livePalettes, createdPalettes, rejectedVQ;
    int failHudPage, depthQuads, depthAttempts, depthBinds;
    int blitAttempts, blitFault;
} MockCounters;

#endif
