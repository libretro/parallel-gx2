#ifndef LATTE_GS_COPY_PARSE_H
#define LATTE_GS_COPY_PARSE_H

/* A geometry shader's copy shader parsed (C89): which ring buffer offset
 * each parameter is fetched from, the export it goes to, and the stream
 * writes. The layout is LatteParsedGSCopyShader's (LatteDecompiler.h). */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GS_COPY_MAX_PARAMS        32
#define GS_COPY_MAX_STREAM_WRITES (GS_COPY_MAX_PARAMS * 4)

typedef struct
{
   uint8_t buffer_index;
   uint16_t offset; /* in the ring buffer the geometry shader writes */
   uint32_t export_array_base;
   uint32_t mem_write_array_size;
   uint32_t mem_write_comp_mask;
} gs_copy_stream_write_t;

typedef struct
{
   uint16_t offset;
   uint16_t gpr;
   uint8_t export_type;
   uint8_t export_param;
} gs_copy_param_t;

typedef struct
{
   gs_copy_param_t params[GS_COPY_MAX_PARAMS];
   int32_t num_params;
   gs_copy_stream_write_t writes[GS_COPY_MAX_STREAM_WRITES];
   uint32_t num_writes;
} gs_copy_shader_t;

#define GS_COPY_OK            0
#define GS_COPY_ALU           1 /* an ALU clause: not taken */
#define GS_COPY_WRITES        2 /* more stream writes than there is room for */
#define GS_COPY_PAST_PROGRAM  3 /* a fetch clause past the program's end */

/* size bytes of program (little-endian words); unknown, where not null,
 * the last control flow instruction it did not know (-1 for none) */
int gs_copy_parse(gs_copy_shader_t *out, const uint8_t *program,
      uint32_t size, int *unknown);

/* the export of the parameter fetched from offset; false for none */
bool gs_copy_export_by_offset(const gs_copy_shader_t *s, uint32_t offset,
      uint32_t *export_type, uint32_t *export_param);

RETRO_END_DECLS

#endif
