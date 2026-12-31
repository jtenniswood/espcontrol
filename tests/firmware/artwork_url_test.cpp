#include "artwork_url.h"

#include <cassert>

using esphome::artwork_image::ArtworkSizePolicy;
using esphome::artwork_image::cap_artwork_url;

int main() {
  constexpr auto match = ArtworkSizePolicy::MATCH_VIEW;
  const std::string proxy = "http://music.local:8097/imageproxy/" + std::string(64, 'a');
  for (const auto &[target, expected] : {std::pair{80, 80}, {120, 160}, {220, 256}, {320, 512},
                                         {480, 512}, {600, 1024}, {720, 1024}, {800, 1024}}) {
    const auto thumbnail = proxy + "?size=" + std::to_string(expected) + "&fmt=jpg#cover";
    assert(cap_artwork_url(proxy + "?size=0&fmt=jpg#cover", target) == thumbnail);
    assert(cap_artwork_url(thumbnail, target) == thumbnail);
    const auto tiny = proxy + "?size=80&fmt=jpg#cover";
    assert(cap_artwork_url(tiny, target) == tiny);
    assert(cap_artwork_url(tiny, target, match) == thumbnail);
  }
  assert(cap_artwork_url(proxy, 1600) == proxy);
  assert(cap_artwork_url(proxy + "/#cover", 128) == proxy + "/?size=160#cover");
  const std::string legacy = "http://music.local/imageproxy?provider=builtin&path=a%252Fb";
  assert(cap_artwork_url(legacy, 320) == legacy + "&size=320");
  assert(cap_artwork_url(legacy + "&size=80", 320, match) == legacy + "&size=320");
  const std::string subsonic = "https://library.example/music/rest/getCoverArt.view?id=c%2F1&s=salt&t=abc";
  assert(cap_artwork_url(subsonic + "&size=1500#art", 480) == subsonic + "&size=480#art");
  assert(cap_artwork_url(subsonic + "&size=96", 480) == subsonic + "&size=96");
  assert(cap_artwork_url(subsonic + "&size=96", 480, match) == subsonic + "&size=480");
  for (const std::string &url : {
           proxy + "?size=abc", proxy + "?size=0&size=512", proxy + "?sig=opaque",
           subsonic + "&size=2000&signature=abc", legacy + "&extra=unrecognised",
           std::string("http://music.local/imageproxy?size=0"), std::string("https://ha/api/media_player_proxy/speaker?cache=/rest/getCoverArt"),
           std::string("https://library/rest/getCoverArt?size=0"), std::string("https://example/cover.jpg")}) {
    assert(cap_artwork_url(url, 320) == url);
    assert(cap_artwork_url(url, 320, match) == url);
  }
  const std::string apple = "https://example.mzstatic.com/art/";
  assert(cap_artwork_url(apple + "2000x2000bb.jpg", 600) == apple + "600x600bb.jpg");
  assert(cap_artwork_url(apple + "320x480bb.JPEG", 600) == apple + "320x480bb.JPEG");
  assert(cap_artwork_url(apple + "320x480bb.heic", 600) == apple + "600x600bb.jpg");
  assert(cap_artwork_url(apple + "80x80bb.jpg", 800, match) == apple + "800x800bb.jpg");
  const auto signed_apple = apple + "80x80bb.jpg?sig=opaque";
  assert(cap_artwork_url(signed_apple, 800, match) == signed_apple);
  for (const char *url : {"https://notmzstatic.com/80x80bb.jpg", "https://mzstatic.com.example/80x80bb.jpg",
                          "https://music.local/imageproxy?path=a&size=80&sig=opaque",
                          "https://ha/api/media_player_proxy/speaker?cache=80x80bb.jpg"})
    assert(cap_artwork_url(url, 800, match) == url);
  for (const char *dimensions : {"2147483648x800", "800x99999999999999999999999",
                                 "x800", "800x", "-1x800", "800x12a"}) {
    const auto malformed = apple + dimensions + "bb.jpg";
    assert(cap_artwork_url(malformed, 600) == malformed);
  }
}
