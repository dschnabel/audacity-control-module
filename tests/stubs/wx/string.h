#pragma once
#include <string>
class wxCharBuffer {
public:
   explicit wxCharBuffer(std::string value) : mValue(std::move(value)) {}
   const char *data() const { return mValue.c_str(); }
private:
   std::string mValue;
};
class wxString {
public:
   wxString(const wchar_t *text);
   wxCharBuffer ToUTF8() const;
};
