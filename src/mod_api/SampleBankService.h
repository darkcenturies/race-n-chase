#ifndef RE3_SAMPLE_BANK_SERVICE_H
#define RE3_SAMPLE_BANK_SERVICE_H
#include <stdint.h>
/* Little-endian PCM16 source bytes and copied sample descriptors. No native
 * tSample table or playback buffer ownership crosses the module boundary. */
typedef struct Re3SampleDescription {uint32_t offset,bytes,frequency,loop_start;int32_t loop_end;} Re3SampleDescription;
typedef struct Re3SampleBankService {
 uint32_t size,version;void* user;
 uint32_t (*bytes)(void*);
 uint32_t (*sample)(void*,uint32_t index,Re3SampleDescription*);
 uint32_t (*copy)(void*,uint32_t offset,uint8_t*,uint32_t bytes);
} Re3SampleBankService;
#endif
