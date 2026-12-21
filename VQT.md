# Reading a VQT texture

Link the [library matching your C runtime](README.md#link-your-application).
Include [cifvq.h](include/cifvq.h) and pass the complete file in memory
to `CIF_DecodeVQT`. The reader accepts linear `0tqv` and `1tqv` files.
It returns an RGB565 codebook and a pointer to each mip level's indices.

The following function reads the upper-left pixel of the base level.
Each index selects four codebook words in row order for a 2 by 2 block.

```c
#include "cifvq.h"

CIF_VQTStatus first_pixel(const void *bytes, unsigned length,
                          unsigned short *pixel)
{
    CIF_VQ image;
    CIF_VQTStatus status;
    if (!pixel) return CIF_VQT_BAD_ARGUMENT;
    status = CIF_DecodeVQT(&image, bytes, length);
    if (status == CIF_VQT_OK)
        *pixel = image.codebook[4 * image.indices[0][0]];
    return status;
}
```

Check for `CIF_VQT_OK` (zero) before reading the result. For a Boolean
success test, use `CIF_ParseVQT`, which returns nonzero on success.
Both functions leave the output record unchanged on failure.

Keep the source bytes alive while using `image.indices`. To release the
file sooner, copy the indices you need. The codebook resides in the
record itself. The example copies a single word, so you can release the
file as soon as the function returns.

If decoding fails, check the status in [cifvq.h](include/cifvq.h).
Each dimension must be a power of two from 8 to 1024. The reader requires
eight-bit indices, consecutive mip levels starting at the base and an
exact file length.
