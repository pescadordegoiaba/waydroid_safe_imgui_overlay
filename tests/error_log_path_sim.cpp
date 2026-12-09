#include <filesystem>
#include <fstream>
#include <iostream>
#include <system_error>
namespace fs=std::filesystem;
static fs::path executable_directory(){std::error_code ec;fs::path exe=fs::read_symlink("/proc/self/exe",ec);if(!ec&&!exe.empty())return exe.parent_path();return fs::current_path(ec);}
int main(){const fs::path p=executable_directory()/"error.log";std::ofstream f(p,std::ios::app);if(!f)return 2;f<<"ERROR_LOG_PATH_SIM=PASS\n";f.close();std::cout<<p.string()<<"\n";return fs::exists(p)?0:3;}
