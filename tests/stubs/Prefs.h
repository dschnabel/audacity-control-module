#pragma once
class IntSetting final {
public:
   IntSetting(const wchar_t *path, int defaultValue);
   int Read() const;
};
