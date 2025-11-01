#ifndef BASE64_h
#define BASE64_h

#include <string>

std::string base64_encode(const unsigned char* bytes_to_encode, size_t in_len);

#endif // BASE64_h