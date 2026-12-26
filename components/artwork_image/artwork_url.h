#pragma once

#include <algorithm>
#include <charconv>
#include <string>
#include <string_view>

namespace esphome {
namespace artwork_image {

inline int hex_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

inline std::string decode_url_param(const std::string &value) {
  std::string decoded;
  decoded.reserve(value.size());
  for (size_t i = 0; i < value.size(); i++) {
    if (value[i] == '%' && i + 2 < value.size()) {
      int hi = hex_value(value[i + 1]);
      int lo = hex_value(value[i + 2]);
      if (hi >= 0 && lo >= 0) {
        decoded.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    decoded.push_back(value[i] == '+' ? ' ' : value[i]);
  }
  return decoded;
}

// A queue often exposes a tiny list thumbnail. Only preloading may ask the
// provider for a larger rendition. Ordinary requests retain their size cap.
enum class ArtworkSizePolicy { CAP, MATCH_VIEW };

/// Rewrite known CDN artwork URLs to cap the requested resolution and
/// force a decodable format (JPEG).
///
/// Apple Music artwork URLs come in two forms:
///   1. Concrete: /3000x3000bb.jpg  (high-res, can OOM the ESP32)
///   2. Template: /{w}x{h}{c}.{f}   (HA proxy can resolve {f} to HEIC)
///
/// The HA media_player_proxy serves whatever format the integration provides,
/// so Apple Music CDN URLs are fetched directly as concrete JPEGs where
/// possible. URLs that don't match a known pattern are returned unchanged.
inline std::string cap_apple_artwork_url(const std::string &url, int max_dim,
                                         ArtworkSizePolicy policy = ArtworkSizePolicy::CAP) {
  std::string dim = std::to_string(max_dim) + "x" + std::to_string(max_dim);

  // Apple Music via HA proxy: extract CDN URL from cache= parameter,
  // rewrite template to concrete JPEG, and fetch directly from CDN.
  auto cache_pos = url.find("cache=");
  if (cache_pos != std::string::npos) {
    std::string cdn_url = url.substr(cache_pos + 6);
    auto amp_pos = cdn_url.find('&');
    if (amp_pos != std::string::npos) {
      cdn_url = cdn_url.substr(0, amp_pos);
    }
    cdn_url = decode_url_param(cdn_url);
    if (cdn_url.find("mzstatic.com") != std::string::npos) {
      auto tpl = cdn_url.find("{w}x{h}");
      if (tpl != std::string::npos) {
        auto slash = cdn_url.rfind('/', tpl);
        if (slash != std::string::npos) {
          return cdn_url.substr(0, slash + 1) + dim + "bb.jpg";
        }
      }

      // Concrete CDN URL inside cache= (no template) - cap dimensions.
      auto bb = cdn_url.rfind("bb.");
      if (bb != std::string::npos) {
        auto x = cdn_url.rfind('x', bb);
        if (x != std::string::npos) {
          auto sl = cdn_url.rfind('/', x);
          if (sl != std::string::npos) {
            return cdn_url.substr(0, sl + 1) + dim + "bb.jpg";
          }
        }
      }
    }
  }

  // Standalone template URL (not behind HA proxy).
  auto tpl_pos = url.find("{w}x{h}");
  if (tpl_pos != std::string::npos) {
    auto slash = url.rfind('/', tpl_pos);
    if (slash != std::string::npos) {
      return url.substr(0, slash + 1) + dim + "bb.jpg";
    }
  }

  // Concrete Apple Music CDN - /{W}x{H}bb.{ext}
  auto bb_pos = url.rfind("bb.");
  if (bb_pos == std::string::npos)
    return url;

  auto x_pos = url.rfind('x', bb_pos);
  if (x_pos == std::string::npos || x_pos == 0)
    return url;

  auto slash_pos = url.rfind('/', x_pos);
  if (slash_pos == std::string::npos)
    return url;

  // Queue hints can contain arbitrary dimensions. Parse both in place so
  // an out-of-range number leaves the URL unchanged without throwing.
  const auto parse_dimension = [&url](size_t first, size_t last, int &value) {
    if (first == last || url[first] == '-') return false;
    const auto parsed = std::from_chars(url.data() + first, url.data() + last, value);
    return parsed.ec == std::errc{} && parsed.ptr == url.data() + last;
  };
  int w = 0, h = 0;
  if (!parse_dimension(slash_pos + 1, x_pos, w) || !parse_dimension(x_pos + 1, bb_pos, h))
    return url;

  std::string ext = url.substr(bb_pos + 3);
  for (char &c : ext) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
  if (policy == ArtworkSizePolicy::CAP && w <= max_dim && h <= max_dim && (ext == "jpg" || ext == "jpeg"))
    return url;

  return url.substr(0, slash_pos + 1) + dim + "bb.jpg";
}

// The modern Music Assistant proxy accepts only these thumbnail sizes.
// 0 requests the original when no thumbnail can cover the view.
inline int music_assistant_thumbnail_size(int target) {
  for (int size : {80, 160, 256, 512, 1024}) {
    if (size >= target) return size;
  }
  return 0;
}

inline bool subsonic_cover_parameter(std::string_view key) {
  // Standard Subsonic authentication, client and response format fields.
  return key == "u" || key == "p" || key == "t" || key == "s" || key == "v" ||
         key == "c" || key == "f" || key == "apiKey";
}

inline std::string cap_artwork_url(const std::string &url, int max_dim = 600,
                                   ArtworkSizePolicy policy = ArtworkSizePolicy::CAP) {
  if (max_dim <= 0) return url;
  const std::string_view full(url);
  const auto end = full.find('#');
  const auto request = full.substr(0, end);
  const auto query = request.find('?');
  const auto location = request.substr(0, query);
  const auto scheme = location.find("://");
  const auto slash = location.find('/', scheme == location.npos ? 0 : scheme + 3);
  const auto path = slash == location.npos ? std::string_view{} : location.substr(slash);

  const bool legacy_proxy = path == "/imageproxy";
  const std::string_view proxy_prefix = "/imageproxy/";
  auto id = path.substr(std::min(path.size(), proxy_prefix.size()));
  if (!id.empty() && id.back() == '/') id.remove_suffix(1);
  const bool id_proxy = path.substr(0, proxy_prefix.size()) == proxy_prefix && id.size() == 64 &&
                        std::all_of(id.begin(), id.end(), [](char c) { return hex_value(c) >= 0; });
  const auto rest = path.rfind("/rest/");
  const bool subsonic = rest != path.npos && (path.substr(rest) == "/rest/getCoverArt" ||
                                               path.substr(rest) == "/rest/getCoverArt.view");
  if (!id_proxy && !legacy_proxy && !subsonic) {
    if (policy == ArtworkSizePolicy::MATCH_VIEW) {
      // Only rewrite plain Apple CDN paths. Keep signed URLs, HA proxies
      // and unrelated hosts with Apple-like filenames byte-for-byte.
      if (scheme == location.npos || slash == location.npos || query != request.npos || end != full.npos)
        return url;
      const auto host = location.substr(scheme + 3, slash - scheme - 3);
      constexpr std::string_view suffix = ".mzstatic.com";
      if (host != "mzstatic.com" &&
          (host.size() <= suffix.size() || host.substr(host.size() - suffix.size()) != suffix))
        return url;
    }
    return cap_apple_artwork_url(url, max_dim, policy);
  }

  const int target = id_proxy ? music_assistant_thumbnail_size(max_dim) : max_dim;
  if (!target) return url;
  // Edit only the size value. Keep encoded paths, credentials and fragments
  // byte-for-byte, and leave unrecognised (e.g. signed) query formats alone.
  bool has_identity = id_proxy;
  size_t size_start = request.npos, size_length = 0;
  size_t pos = query == request.npos ? request.size() : query + 1;
  while (pos < request.size()) {
    const auto next = request.find('&', pos);
    const auto param = request.substr(pos, next - pos);
    const auto eq = param.find('=');
    if (eq == param.npos) return url;
    const auto key = param.substr(0, eq);
    const auto value = param.substr(eq + 1);
    if (key == "size") {
      int current = 0;
      const auto parsed = std::from_chars(value.data(), value.data() + value.size(), current);
      if (size_start != request.npos || parsed.ec != std::errc{} ||
          parsed.ptr != value.data() + value.size() || current < 0 ||
          current == target || (policy == ArtworkSizePolicy::CAP && current > 0 && current < target)) return url;
      size_start = pos + eq + 1;
      size_length = value.size();
    } else if ((legacy_proxy && key == "path") || (subsonic && key == "id")) {
      has_identity = !value.empty();
    } else {
      const bool recognized = subsonic ? subsonic_cover_parameter(key)
                                       : key == "fmt" || (legacy_proxy && key == "provider");
      if (!recognized) return url;
    }
    if (next == request.npos) break;
    pos = next + 1;
  }
  if (!has_identity) return url;
  std::string result = url;
  if (size_start != request.npos) {
    result.replace(size_start, size_length, std::to_string(target));
    return result;
  }
  std::string_view separator = "&";
  if (query == request.npos) separator = "?";
  else if (query + 1 == request.size() || request.back() == '&') separator = "";
  result.insert(request.size(), std::string(separator) + "size=" + std::to_string(target));
  return result;
}

}  // namespace artwork_image
}  // namespace esphome
