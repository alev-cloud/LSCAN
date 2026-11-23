#ifndef LSCAN_UTILITY_H
#define LSCAN_UTILITY_H

#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <set>
#include <chrono>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <sys/time.h>
#include <unordered_map>
typedef unsigned int ui;

FILE* open_file(const char* file_name, const char* mode);

#endif
