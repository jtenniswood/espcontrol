#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// Shared pure discovery policy for card binding and staged dependency planning.
constexpr const char *DEFAULT_MEDIA_SPEAKER_DISCOVERY_ENTITY = "sensor.speaker_group";

inline std::string media_group_trim(std::string value) {
  size_t first = value.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return "";
  size_t last = value.find_last_not_of(" \t\r\n");
  value = value.substr(first, last - first + 1);
  if (value.size() >= 2 &&
      ((value.front() == '\'' && value.back() == '\'') ||
       (value.front() == '"' && value.back() == '"'))) {
    value = value.substr(1, value.size() - 2);
  }
  return value;
}

inline std::string media_group_discovery_entity(const std::string &configured) {
  std::string entity_id = media_group_trim(configured);
  return entity_id.empty() ? DEFAULT_MEDIA_SPEAKER_DISCOVERY_ENTITY : entity_id;
}

inline const char *media_group_discovery_attribute(const std::string &entity_id) {
  return entity_id.rfind("sensor.", 0) == 0 ? "data" : "entity_id";
}

inline bool media_group_valid_entity_id(const std::string &entity_id) {
  constexpr const char *prefix = "media_player.";
  if (entity_id.rfind(prefix, 0) != 0 || entity_id.size() <= std::strlen(prefix)) return false;
  for (size_t i = std::strlen(prefix); i < entity_id.size(); i++) {
    unsigned char ch = static_cast<unsigned char>(entity_id[i]);
    if (!std::isalnum(ch) && ch != '_') return false;
  }
  return true;
}

inline void media_group_append_unique(std::vector<std::string> &out,
                                      const std::string &value) {
  std::string entity_id = media_group_trim(value);
  if (!media_group_valid_entity_id(entity_id)) return;
  if (std::find(out.begin(), out.end(), entity_id) == out.end()) out.push_back(entity_id);
}

inline std::vector<std::string> media_group_parse_entity_list(const char *raw,
                                                              size_t raw_size,
                                                              size_t maximum = SIZE_MAX) {
  std::vector<std::string> out;
  if (!raw || raw_size == 0 || maximum == 0) return out;
  std::string token;
  char quote = 0;
  bool escaped = false;
  for (size_t i = 0; i < raw_size; i++) {
    char ch = raw[i];
    if (escaped) {
      token.push_back(ch);
      escaped = false;
      continue;
    }
    if (ch == '\\' && quote != 0) {
      escaped = true;
      continue;
    }
    if ((ch == '\'' || ch == '"')) {
      if (quote == 0) quote = ch;
      else if (quote == ch) quote = 0;
      else token.push_back(ch);
      continue;
    }
    if (quote == 0 && (ch == ',' || ch == '[' || ch == ']')) {
      media_group_append_unique(out, token);
      if (out.size() == maximum) return out;
      token.clear();
      continue;
    }
    token.push_back(ch);
  }
  media_group_append_unique(out, token);
  return out;
}

inline std::vector<std::string> media_group_parse_entity_list(const std::string &raw) {
  return media_group_parse_entity_list(raw.data(), raw.size());
}

// Live readings taken straight from a grouped speaker's own Home Assistant
// entity. Not every installation has a discovery sensor, and one that exists
// can lag behind the player, so these readings take precedence over it.
struct MediaGroupMemberReading {
  std::string entity_id;
  std::string friendly_name;
  bool volume_reported = false;
  bool volume_known = false;
  int volume_pct = 0;
  bool state_known = false;
  bool available = true;
};

constexpr size_t MEDIA_GROUP_MEMBER_READINGS_MAX = 16;

inline bool media_group_parse_volume_level(const std::string &raw, int *volume_pct) {
  std::string value = media_group_trim(raw);
  if (value.empty() || !volume_pct) return false;
  char *end = nullptr;
  float level = std::strtof(value.c_str(), &end);
  if (!end || end == value.c_str() || !std::isfinite(level)) return false;
  *volume_pct = static_cast<int>(std::lround(std::clamp(level, 0.0f, 1.0f) * 100.0f));
  return true;
}
