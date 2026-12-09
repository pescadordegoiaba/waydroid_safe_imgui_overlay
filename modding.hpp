#pragma once
#include <functional>
#include <string>

namespace Modding {
using LogCallback = std::function<void(const std::string&)>;
using AttachCallback = std::function<int(const std::string& package)>;
void draw(int target_pid, const std::string& package_name, const LogCallback& log);
void set_attach_callbacks(AttachCallback on_attach, AttachCallback on_inject);
void draw_v25_overlay(float display_width, float display_height);
void shutdown();
void configure_error_log(const std::string& path);
void poll_error_log();
std::string error_log_path();
bool self_test(std::string& report);
bool unity_runtime_report(int target_pid, std::string& report);
} // namespace Modding
