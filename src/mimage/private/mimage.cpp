// TU header --------------------------------------------
#include "mimage/public/mimage.h"

// c++ headers ------------------------------------------
#include <cstring>

#include <span>
#include <string_view>
#include <regex>

// external headers -------------------------------------
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

// public project headers -------------------------------
#include "mbase/public/platform.h"
#include "mbase/public/log.h"

// ------------------------------------------------------

namespace mimage {

std::optional<DecodedImage> DecodeImage(std::byte const* coded_bytes, uint32_t coded_bytes_len) {
  constexpr int kChannels = 4;

  int x, y, channels_in_file;

  stbi_uc* stbi_pixels = stbi_load_from_memory(reinterpret_cast<unsigned char const*>(coded_bytes), static_cast<int>(coded_bytes_len), &x, &y, &channels_in_file, kChannels);
  if (stbi_pixels == nullptr) {
    return std::nullopt;
  }

  DecodedImage decoded_image;
  decoded_image.width = static_cast<uint32_t>(x);
  decoded_image.height = static_cast<uint32_t>(y);
  decoded_image.rgba_pixels.resize(static_cast<size_t>(x) * static_cast<size_t>(y) * kChannels);
  memcpy(decoded_image.rgba_pixels.data(), stbi_pixels, decoded_image.rgba_pixels.size());

  stbi_image_free(stbi_pixels);

  return decoded_image;
}

std::optional<DecodedImageFloat> DecodeImageFloat(std::byte const* coded_bytes, uint32_t coded_bytes_len) {
  constexpr int kChannels = 4;

  int x, y, channels_in_file;

  float* stbi_pixels = stbi_loadf_from_memory(reinterpret_cast<unsigned char const*>(coded_bytes), static_cast<int>(coded_bytes_len), &x, &y, &channels_in_file, kChannels);
  if (stbi_pixels == nullptr) {
    return std::nullopt;
  }

  DecodedImageFloat decoded_image;
  decoded_image.width = static_cast<uint32_t>(x);
  decoded_image.height = static_cast<uint32_t>(y);
  decoded_image.rgba_pixels.resize(static_cast<size_t>(x) * static_cast<size_t>(y) * kChannels);
  memcpy(decoded_image.rgba_pixels.data(), stbi_pixels, decoded_image.rgba_pixels.size() * sizeof(float));

  stbi_image_free(stbi_pixels);

  return decoded_image;
}

std::optional<DecodedImageFloat> DecodeImageFloatRadianceHdr(std::byte const* coded_bytes, uint32_t coded_bytes_len) {
  std::byte const* const end = coded_bytes + coded_bytes_len;
  std::byte const* ptr = coded_bytes;

  std::string_view line;
  auto read_next_line = [&line, &ptr, &coded_bytes, &coded_bytes_len]() -> bool {
    line = {};

    std::byte const* p = static_cast<std::byte const*>(memchr(ptr, '\n', coded_bytes_len - (ptr - coded_bytes)));
    if (coded_bytes + coded_bytes_len <= p) {
      return false;
    }

    line = std::string_view(reinterpret_cast<char const*>(ptr), static_cast<size_t>(std::distance(ptr, p)));

    ptr = p + 1;
    
    return true;
  };

  // Radiance HDR marker
  if (!read_next_line()) {
    return std::nullopt;
  }
  if (line != "#?RADIANCE") {
    MBASE_LOG_ERROR("Invalid Radiance HDR file: \"{}\"", line);
    return std::nullopt;
  }

  auto read_next_noncomment_line = [&line, &read_next_line]() -> bool {
    while (true) {
      if (!read_next_line()) {
        return false;
      }
      if (line.empty() || line[0] != '#') {
        return true;
      }
    }
    return false;
  };

  if (!read_next_noncomment_line()) {
    return std::nullopt;
  }

  if (line != "FORMAT=32-bit_rle_rgbe") {
    MBASE_LOG_ERROR("Radiance HDR file with unsupported FORMAT: \"{}\"", line);
    return std::nullopt;
  }

  while (true) {
    if (!read_next_noncomment_line()) {
      return std::nullopt;
    }
    
    if (line.empty()) {
      break;
    }

    // TODO: GAMMA, EXPOSURE ?
  }

  // Image size
  uint32_t width = 0;
  uint32_t height = 0;
  {
    if (!read_next_noncomment_line()) {
      return std::nullopt;
    }

    std::regex const pattern(R"(\-Y\s+(\d+)\s+\+X\s(\d+))");
    std::match_results<std::string_view::const_iterator> match;
    if (!std::regex_match(line.begin(), line.end(), match, pattern)) {
      MBASE_LOG_ERROR("Invalid Radiance HDR file: \"{}\"", line);
      return std::nullopt;
    }

    if (match.size() != 3) {
      MBASE_LOG_ERROR("Invalid Radiance HDR file: \"{}\"", line);
      return std::nullopt;
    }

    std::string_view width_str(match[1].first, match[1].second);
    std::string_view height_str(match[2].first, match[2].second);

    try {
      width = std::stoul(std::string(width_str));
      height = std::stoul(std::string(height_str));
    }
    catch (std::invalid_argument const&) {
      MBASE_LOG_ERROR("Invalid Radiance HDR file: \"{}\"", line);
      return std::nullopt;
    }
    catch (std::out_of_range const&) {
      MBASE_LOG_ERROR("Invalid Radiance HDR file: \"{}\"", line);
      return std::nullopt;
    }
  }

  std::span<std::byte const> bytes;
  auto read_bytes = [&bytes, &ptr, &end](uint32_t len) -> bool {
    bytes = {};

    if (ptr + len > end) {
      return false;
    }

    bytes = std::span<std::byte const>(ptr, len);
    ptr += len;
    return true;
  };

  // Output
  DecodedImageFloat decoded_image;
  decoded_image.width = static_cast<uint32_t>(width);
  decoded_image.height = static_cast<uint32_t>(height);
  decoded_image.rgba_pixels.resize(width * height * 4);

  // Work area, scanline by scanline.
  std::vector<std::byte> scanline_r;
  std::vector<std::byte> scanline_g;
  std::vector<std::byte> scanline_b;
  std::vector<std::byte> scanline_e;
  scanline_r.resize(width);
  scanline_g.resize(width);
  scanline_b.resize(width);
  scanline_e.resize(width);

  for (uint32_t y = 0; y < height; ++y) {
    // 2-byte scanline magic
    {
      if (!read_bytes(2)) {
        return std::nullopt;
      }

      if (memcmp(bytes.data(), "\x02\x02", 2) != 0) {
        MBASE_LOG_ERROR("Invalid Radiance HDR file: Unexpected scanline magic");
        return std::nullopt;
      }
    }

    // Scanline length; can be used for extra validation.
    {
      if (!read_bytes(2)) {
        return std::nullopt;
      }

#if MBASE_ENDIAN_ORDER == MBASE_ENDIAN_LITTLE
      uint32_t const scanline_len = (static_cast<uint32_t>(bytes[0]) << 8) | static_cast<uint32_t>(bytes[1]);
#elif MBASE_ENDIAN_ORDER == MBASE_ENDIAN_BIG
      uint32_t const scanline_len = (static_cast<uint32_t>(bytes[1]) << 8) | static_cast<uint32_t>(bytes[0]);
#else
  #error "Unsupported MBASE_ENDIAN_ORDER !"
#endif
      if (scanline_len != width) {
        MBASE_LOG_ERROR("Invalid Radiance HDR file: Unexpected scanline length {} vs. {}", scanline_len, width);
        return std::nullopt;
      }
    }

    for (uint32_t component = 0; component < 4; ++component) {
      std::byte* dst = nullptr;
      switch (component) {
      case 0:
        dst = scanline_r.data();
        break;
      case 1:
        dst = scanline_g.data();
        break;
      case 2:
        dst = scanline_b.data();
        break;
      case 3:
        dst = scanline_e.data();
        break;
      }

      uint32_t x = 0;
      while (x < width) {
        if (!read_bytes(1)) {
          return std::nullopt;
        }

        if (std::byte(0x80) < bytes[0]) {
          uint32_t const rle_len = static_cast<uint32_t>(bytes[0]) - 0x80;
 
          if (!read_bytes(1)) {
            return std::nullopt;
          }

          memset(dst + x, static_cast<int>(bytes[0]), rle_len);
          x += rle_len;
        }
        else {
          uint32_t const uncompressed_len = static_cast<uint32_t>(bytes[0]);

          if (!read_bytes(uncompressed_len)) {
            return std::nullopt;
          }

          memcpy(dst + x, bytes.data(), uncompressed_len);
          x += uncompressed_len;
        }
      }
    }

    for (uint32_t x = 0; x < width; ++x) {
      constexpr float kAlpha = 1.0f;

      uint32_t const e = uint32_t(scanline_e[x]);

      float r = 0.0f, g = 0.0f, b = 0.0f;
      if (e != 0) {
        r = (float(scanline_r[x]) / 255.0f) * ldexp(1.0f, e - 0x80);
        g = (float(scanline_g[x]) / 255.0f) * ldexp(1.0f, e - 0x80);
        b = (float(scanline_b[x]) / 255.0f) * ldexp(1.0f, e - 0x80);
      }
      else {
        r = g = b = 0.0f;
      }

      decoded_image.rgba_pixels[(4 * width) * y + (4 * x) + 0] = r;
      decoded_image.rgba_pixels[(4 * width) * y + (4 * x) + 1] = g;
      decoded_image.rgba_pixels[(4 * width) * y + (4 * x) + 2] = b;
      decoded_image.rgba_pixels[(4 * width) * y + (4 * x) + 3] = kAlpha;
    }
  }

  return decoded_image;
}

} // namespace mimage

#if MIMAGE_CONFIG_CINTERFACE

extern "C" {

uint32_t MIMAGE_CALL MiDecodeImageRgba(
  uint8_t const* coded_bytes,
  uint32_t coded_bytes_len,
  uint32_t* out_width,
  uint32_t* out_height,
  uint8_t* out_rgba_pixels
) {
  std::optional<mimage::DecodedImage> opt_decoded_image = mimage::DecodeImage(
    reinterpret_cast<std::byte const*>(coded_bytes),
    coded_bytes_len
  );
  if (!opt_decoded_image.has_value()) {
    return 0;
  }

  mimage::DecodedImage const& decoded_image = opt_decoded_image.value();
  *out_width = decoded_image.width;
  *out_height = decoded_image.height;
  memcpy(out_rgba_pixels, decoded_image.rgba_pixels.data(), decoded_image.rgba_pixels.size());

  return 1;
}

}

#endif // MIMAGE_CONFIG_CINTERFACE

