#include "amf.h"

void Amf::WriteString(std::vector<uint8_t> &out, const std::string &str) {
  out.push_back(ToByte(Amf0Type::String));
  uint16_t len = str.length();
  out.push_back((len >> 8) & 0xFF);
  out.push_back(len & 0xFF);
  out.insert(out.end(), str.begin(), str.end());
}

void Amf::WriteNumber(std::vector<uint8_t> &out, double val) {
  out.push_back(ToByte(Amf0Type::Number));
  uint64_t bits;
  memcpy(&bits, &val, sizeof(val));
  for (int i = 7; i >= 0; --i) {
    out.push_back((bits >> (i * 8)) & 0xFF);
  }
}

void Amf::WriteBoolean(std::vector<uint8_t> &out, bool val) {
  out.push_back(ToByte(Amf0Type::Boolean));
  out.push_back(val ? 0x01 : 0x00);
}

void Amf::WriteNull(std::vector<uint8_t> &out) { out.push_back(ToByte(Amf0Type::Null)); }

void Amf::WriteObjectStart(std::vector<uint8_t> &out) { out.push_back(ToByte(Amf0Type::ObjectStart)); }

void Amf::WriteKeyValue(std::vector<uint8_t> &out, const std::string &key, const std::string &value) {
  uint16_t len = key.length();
  out.push_back((len >> 8) & 0xFF);
  out.push_back(len & 0xFF);
  out.insert(out.end(), key.begin(), key.end());
  WriteString(out, value);
}

void Amf::WriteKeyValue(std::vector<uint8_t> &out, const std::string &key, double value) {
  uint16_t len = key.length();
  out.push_back((len >> 8) & 0xFF);
  out.push_back(len & 0xFF);
  out.insert(out.end(), key.begin(), key.end());
  WriteNumber(out, value);
}

void Amf::WriteKeyValue(std::vector<uint8_t> &out, const std::string &key, const char *value) {
  WriteKeyValue(out, key, std::string(value));
}

void Amf::WriteKeyValue(std::vector<uint8_t> &out, const std::string &key, bool value) {
  uint16_t len = key.length();
  out.push_back((len >> 8) & 0xFF);
  out.push_back(len & 0xFF);
  out.insert(out.end(), key.begin(), key.end());
  WriteBoolean(out, value);
}

void Amf::WriteObjectEnd(std::vector<uint8_t> &out) {
  out.push_back(0x00);
  out.push_back(0x00);
  out.push_back(ToByte(Amf0Type::ObjectEnd));
}

std::string Amf::ReadString(const std::vector<uint8_t> &buf, size_t &offset) {
  if (offset >= buf.size() || buf[offset] != ToByte(Amf0Type::String))
    throw std::runtime_error("Invalid AMF0 String type");

  offset++; // skip type

  if (offset + 2 > buf.size())
    throw std::runtime_error("Invalid AMF0 String length");

  uint16_t len = (buf[offset] << 8) | buf[offset + 1];
  offset += 2;

  if (offset + len > buf.size())
    throw std::runtime_error("String length out of range");

  std::string str(buf.begin() + offset, buf.begin() + offset + len);
  offset += len;
  return str;
}

double Amf::ReadNumber(const std::vector<uint8_t> &buf, size_t &offset) {
  if (offset >= buf.size() || buf[offset] != ToByte(Amf0Type::Number))
    throw std::runtime_error("Invalid AMF0 Number type");

  offset++; // skip type

  if (offset + 8 > buf.size())
    throw std::runtime_error("Invalid AMF0 Number size");

  uint64_t bits = 0;
  for (int i = 0; i < 8; ++i) {
    bits = (bits << 8) | buf[offset++];
  }

  double value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

bool Amf::ReadBoolean(const std::vector<uint8_t> &buf, size_t &offset) {
  if (offset >= buf.size() || buf[offset] != ToByte(Amf0Type::Boolean))
    throw std::runtime_error("Invalid AMF0 Boolean type");

  offset++; // skip type

  if (offset >= buf.size())
    throw std::runtime_error("AMF0 Boolean missing value");

  return buf[offset++] != 0;
}

Amf::Object Amf::ReadObject(const std::vector<uint8_t> &buf, size_t &offset) {
  if (offset >= buf.size() || buf[offset] != ToByte(Amf0Type::ObjectStart)) // AMF0 Object
    throw std::runtime_error("Invalid AMF0 Object type");

  offset++; // skip type byte

  Object obj;

  while (true) {
    // 1. check for object end marker: 0x00 0x00 0x09
    if (offset + 3 <= buf.size() && buf[offset] == 0x00 && buf[offset + 1] == 0x00 && buf[offset + 2] == 0x09) {
      offset += 3;
      break;
    }

    // 2. parse key
    if (offset + 2 > buf.size())
      throw std::runtime_error("Invalid object key length");

    uint16_t keyLen = (buf[offset] << 8) | buf[offset + 1];
    offset += 2;

    if (offset + keyLen > buf.size())
      throw std::runtime_error("Object key out of range");

    std::string key(buf.begin() + offset, buf.begin() + offset + keyLen);
    offset += keyLen;

    // 3. parse value (recursive dispatch)
    if (offset >= buf.size())
      throw std::runtime_error("Missing value after object key");

    uint8_t type = buf[offset];
    std::shared_ptr<Value> value = std::make_shared<Value>();

    switch (type) {
    case 0x00: // Number
      *value = ReadNumber(buf, offset);
      break;
    case 0x01: // Boolean
      *value = ReadBoolean(buf, offset);
      break;
    case 0x02: // String
      *value = ReadString(buf, offset);
      break;
    case 0x03: // Object (nested)
      *value = ReadObject(buf, offset);
      break;
    case 0x05:  // Null
      offset++; // skip type
      *value = nullptr;
      break;
    default:
      throw std::runtime_error("Unsupported AMF0 value type in Object");
    }

    obj[key] = value;
  }

  return obj;
}

double Amf::GetNumber(const Object &obj, const std::string &key) {
  auto it = obj.find(key);
  if (it == obj.end() || !it->second)
    throw std::runtime_error("Key not found or null");

  if (auto p = std::get_if<double>(it->second.get())) {
    return *p;
  }
  throw std::runtime_error("Value is not a number");
}

std::string Amf::GetString(const Object &obj, const std::string &key) {
  auto it = obj.find(key);
  if (it == obj.end() || !it->second)
    throw std::runtime_error("Key not found or null");

  if (auto p = std::get_if<std::string>(it->second.get())) {
    return *p;
  }
  throw std::runtime_error("Value is not a string");
}

bool Amf::GetBoolean(const Object &obj, const std::string &key) {
  auto it = obj.find(key);
  if (it == obj.end() || !it->second)
    throw std::runtime_error("Key not found or null");

  if (auto p = std::get_if<bool>(it->second.get())) {
    return *p;
  }
  throw std::runtime_error("Value is not a boolean");
}
