#pragma once
namespace render {
unsigned program(const char *vs, const char *fs);  // logs what the compiler says if it fails
void initPost();
}
