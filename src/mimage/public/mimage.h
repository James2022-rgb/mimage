#pragma once

#if defined(__cplusplus)
# include <cstdint>
# include <cstddef>

# include <optional>
# include <vector>
#else
# include <stdint.h>
#endif

#if !defined(MIMAGE_CONFIG_CINTERFACE)
# define MIMAGE_CONFIG_CINTERFACE (1)
#endif

#if defined(__cplusplus)

namespace mimage {

struct DecodedImage final {
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<std::byte> rgba_pixels;
};

struct DecodedImageFloat final {
  uint32_t width = 0;
  uint32_t height = 0;
  std::vector<float> rgba_pixels;
};

std::optional<DecodedImage> DecodeImage(std::byte const* coded_bytes, uint32_t coded_bytes_len);

std::optional<DecodedImageFloat> DecodeImageFloat(std::byte const* coded_bytes, uint32_t coded_bytes_len);

std::optional<DecodedImageFloat> DecodeImageFloatRadianceHdr(std::byte const* coded_bytes, uint32_t coded_bytes_len);

} // namespace mimage

#endif // defined(__cplusplus)

#if MIMAGE_CONFIG_CINTERFACE

#if !defined(MIMAGE_CALL)
# define MIMAGE_CALL __cdecl
#endif

# if defined(__cplusplus)
extern "C" {
# endif

uint32_t MIMAGE_CALL MiDecodeImageRgba(
  uint8_t const* coded_bytes,
  uint32_t coded_bytes_len,
  uint32_t* out_width,
  uint32_t* out_height,
  uint8_t* out_rgba_pixels
);

# if defined(__cplusplus)
}
# endif
#endif // MIMAGE_CONFIG_CINTERFACE

