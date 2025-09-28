#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

enum class Amf0Type : uint8_t {
  Number = 0x00,
  Boolean = 0x01,
  String = 0x02,
  ObjectStart = 0x03,
  Null = 0x05,
  ObjectEnd = 0x09
};

constexpr uint8_t ToByte(Amf0Type type) { return static_cast<uint8_t>(type); }

class Amf {

public:
  struct Value;
  using Object = std::map<std::string, std::shared_ptr<Value>>;
  struct Value : public std::variant<std::nullptr_t, bool, double, std::string, Object> {
    using variant::variant;
  };

  static void WriteString(std::vector<uint8_t> &out, const std::string &str);
  static void WriteNumber(std::vector<uint8_t> &out, double value);
  static void WriteBoolean(std::vector<uint8_t> &out, bool value);
  static void WriteNull(std::vector<uint8_t> &out);
  static void WriteObjectStart(std::vector<uint8_t> &out);
  static void WriteKeyValue(std::vector<uint8_t> &out, const std::string &key, const std::string &value);
  static void WriteKeyValue(std::vector<uint8_t> &out, const std::string &key, const char *value);
  static void WriteKeyValue(std::vector<uint8_t> &out, const std::string &key, double value);
  static void WriteKeyValue(std::vector<uint8_t> &out, const std::string &key, bool value);
  static void WriteObjectEnd(std::vector<uint8_t> &out);

  static std::string ReadString(const std::vector<uint8_t> &buf, size_t &offset);
  static double ReadNumber(const std::vector<uint8_t> &buf, size_t &offset);
  static bool ReadBoolean(const std::vector<uint8_t> &buf, size_t &offset);
  static Object ReadObject(const std::vector<uint8_t> &buf, size_t &offset);

  static double GetNumber(const Object &obj, const std::string &key);
  static std::string GetString(const Object &obj, const std::string &key);
  static bool GetBoolean(const Object &obj, const std::string &key);
};