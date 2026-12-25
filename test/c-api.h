// SPDX-License-Identifier: MIT

extern "C" void send_message();
extern "C" void send_bytes(void const*);
extern "C" void move();
extern "C" void call_once();
extern "C" void tm();
extern "C" void release_handle(int);
extern "C" void declared_here();
extern "C" int at_quick_exit(void (*)());
extern "C" void quick_exit(int);
extern "C" void _Exit(int);
#if defined(__cpp_char8_t)
extern "C" decltype(sizeof(0)) c8rtomb(char*, char8_t, void*);
#endif
