// graw2 - ReXGlue Recompiled Project (Tom Clancy's Ghost Recon Advanced Warfighter 2, Xbox 360)
//
// Switching programs. GRAW 2 is several executables on one disc: the front end + multiplayer (default.xex, Red
// Storm engine) and the campaign (Yeti_Final_Xenon.xex, YETI engine, with its AI DLL). On the console the running
// one calls XamLoaderLaunchTitle and the console reboots into the other, keeping the launch data. Here each guest
// executable is its own host exe; when the title asks for another program, start that exe with the launch data
// (--launch_data_file) and the same command line, and let this one end. Used by both apps (graw2_app.h,
// campaign/src/graw2_campaign_app.h). Header only: each exe includes it from exactly one translation unit.

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#else
#include <cerrno>
#include <csignal>
#include <iterator>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#endif

REXCVAR_DEFINE_STRING(input_script_after_launch, "", "Input",
                      "Tests: the input script the next program (after a title relaunch) runs instead of this "
                      "one's input_script");

namespace graw2 {

// Guest executable (file name, any case) -> host exe next to this one. Programs not built yet map to nothing.
inline std::string HostExeForGuest(const std::string& guest_path) {
  std::string name = guest_path.substr(guest_path.find_last_of("\\/:") + 1);
  // XLaunchNewImage paths can carry arguments after the file name.
  if (auto space = name.find(".xex"); space != std::string::npos) {
    name.resize(space + 4);
  }
  std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  if (name == "default.xex") return "graw2";
  if (name == "yeti_final_xenon.xex") return "graw2_campaign";
  return {};
}

#if defined(_WIN32)
// This process's arguments (without the program name), as given.
inline std::vector<std::wstring> OwnArguments() {
  std::vector<std::wstring> out;
  int argc = 0;
  if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
    for (int i = 1; i < argc; ++i) out.emplace_back(argv[i]);
    LocalFree(argv);
  }
  return out;
}

inline std::wstring QuoteArgument(const std::wstring& a) {
  if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
  std::wstring q = L"\"";
  size_t backslashes = 0;
  for (wchar_t c : a) {
    if (c == L'\\') { ++backslashes; continue; }
    if (c == L'"') q.append(backslashes * 2 + 1, L'\\');
    else q.append(backslashes, L'\\');
    backslashes = 0;
    q.push_back(c);
  }
  q.append(backslashes * 2, L'\\');
  q.push_back(L'"');
  return q;
}
#else
// This process's arguments (without the program name), as given.
inline std::vector<std::string> OwnArguments() {
  std::ifstream in("/proc/self/cmdline", std::ios::binary);
  const std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  std::vector<std::string> out;
  for (size_t at = 0; at < all.size();) {
    const size_t end = std::min(all.find('\0', at), all.size());
    out.push_back(all.substr(at, end - at));
    at = end + 1;
  }
  if (!out.empty()) out.erase(out.begin());
  return out;
}

// Starts exe with these arguments in its own folder; its process id, or -1.
inline pid_t Spawn(const std::filesystem::path& exe, std::vector<std::string> args) {
  args.insert(args.begin(), exe.string());
  std::vector<char*> argv;
  for (std::string& a : args) argv.push_back(a.data());
  argv.push_back(nullptr);
  const std::string dir = exe.parent_path().string();
  const pid_t pid = fork();
  if (pid == 0) {  // only async-signal-safe calls here: the parent has threads
    if (chdir(dir.c_str()) == 0) execv(argv[0], argv.data());
    _exit(127);
  }
  return pid;
}

// Waits for a program Spawn started: its exit code; -1 when it was stopped after the time limit (0 = no limit).
inline int WaitFor(pid_t pid, std::chrono::seconds limit) {
  const auto start = std::chrono::steady_clock::now();
  int status = 0;
  for (;;) {
    const pid_t r = waitpid(pid, &status, limit.count() ? WNOHANG : 0);
    if (r == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    if (r < 0 && errno != EINTR) return -1;
    if (limit.count() && std::chrono::steady_clock::now() - start > limit) {
      kill(pid, SIGKILL);
      waitpid(pid, &status, 0);
      return -1;
    }
    if (r == 0) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
}
#endif

// Starts the program the title asked for. Returns true when it was started.
inline bool LaunchProgram(const std::string& guest_path, uint32_t flags, const std::vector<uint8_t>& launch_data,
                          const std::filesystem::path& user_data_root) {
  const std::string exe_name = HostExeForGuest(guest_path);
  if (exe_name.empty()) {
    REXLOG_ERROR("graw2: the title asked for '{}', which this port has no program for", guest_path);
    return false;
  }
#if defined(_WIN32)
  const auto exe = rex::filesystem::GetExecutableFolder() / (exe_name + ".exe");
  if (!std::filesystem::exists(exe)) {
    REXLOG_ERROR("graw2: '{}' needs {}, which is not next to this exe", guest_path, exe.string());
    return false;
  }
  // The launch data goes in the user-data folder (each scripted run has its own), else next to the exe.
  const auto root = user_data_root.empty() ? exe.parent_path() : user_data_root;
  std::error_code ec;
  std::filesystem::create_directories(root, ec);
  const auto data_file = root / "launch_data.bin";
  {
    std::ofstream out(data_file, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(launch_data.data()), std::streamsize(launch_data.size()));
  }
  std::wstring cmd = QuoteArgument(exe.wstring());
  const std::string next_script = REXCVAR_GET(input_script_after_launch);
  for (const auto& a : OwnArguments()) {
    if (a.rfind(L"--launch_data_file", 0) == 0 || a.rfind(L"--input_script_after_launch", 0) == 0) continue;
    if (!next_script.empty() && a.rfind(L"--input_script=", 0) == 0) continue;
    cmd += L" " + QuoteArgument(a);
  }
  if (!next_script.empty()) {
    cmd += L" " + QuoteArgument(L"--input_script=" + std::filesystem::u8path(next_script).wstring());
  }
  cmd += L" " + QuoteArgument(L"--launch_data_file=" + data_file.wstring());
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  const auto dir = exe.parent_path().wstring();
  if (!CreateProcessW(exe.wstring().c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si,
                      &pi)) {
    REXLOG_ERROR("graw2: could not start {} (error {})", exe.string(), GetLastError());
    return false;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  REXLOG_INFO("graw2: '{}' (flags {:08X}, {} bytes of launch data) -> started {} (pid {})", guest_path, flags,
              launch_data.size(), exe.filename().string(), pi.dwProcessId);
  return true;
#else
  const auto exe = rex::filesystem::GetExecutableFolder() / exe_name;
  std::error_code ec;
  if (!std::filesystem::exists(exe, ec)) {
    REXLOG_ERROR("graw2: '{}' needs {}, which is not next to this program", guest_path, exe.string());
    return false;
  }
  // The launch data goes in the user-data folder: a release's own folder may be read-only.
  const auto root = std::filesystem::absolute(user_data_root.empty() ? exe.parent_path() : user_data_root, ec);
  std::filesystem::create_directories(root, ec);
  const auto data_file = root / "launch_data.bin";
  {
    std::ofstream out(data_file, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(launch_data.data()), std::streamsize(launch_data.size()));
    if (!out) {
      REXLOG_ERROR("graw2: could not write {}", data_file.string());
      return false;
    }
  }
  const std::string next_script = REXCVAR_GET(input_script_after_launch);
  std::vector<std::string> args;
  for (const auto& a : OwnArguments()) {
    if (a.rfind("--launch_data_file", 0) == 0 || a.rfind("--input_script_after_launch", 0) == 0) continue;
    if (!next_script.empty() && a.rfind("--input_script=", 0) == 0) continue;
    args.push_back(a);
  }
  if (!next_script.empty()) args.push_back("--input_script=" + next_script);
  args.push_back("--launch_data_file=" + data_file.string());
  const pid_t pid = Spawn(exe, std::move(args));
  if (pid < 0) {
    REXLOG_ERROR("graw2: could not start {} (error {})", exe.string(), errno);
    return false;
  }
  REXLOG_INFO("graw2: '{}' (flags {:08X}, {} bytes of launch data) -> started {} (pid {})", guest_path, flags,
              launch_data.size(), exe_name, pid);
  return true;
#endif
}

// PC SETTINGS > Restart the game > Yes: this program again, with the same command line (its settings are saved by
// then), told to wait until this process has ended (graw2_restart_wait_pid). A scripted run's script isn't run
// again: input_script_after_launch, if given, is the new one's script. The caller then closes the window.
inline bool RestartSelf() {
#if defined(_WIN32)
  wchar_t path[MAX_PATH] = {};
  GetModuleFileNameW(nullptr, path, MAX_PATH);
  const std::filesystem::path exe = path;
  std::wstring cmd = QuoteArgument(exe.wstring());
  const std::string next_script = REXCVAR_GET(input_script_after_launch);
  for (const auto& a : OwnArguments()) {
    // The script itself (not --input_script_snap_dir and the others) and an earlier restart's wait.
    if (a.rfind(L"--input_script=", 0) == 0 || a == L"--input_script" || a.rfind(L"--input_script_after_launch", 0) == 0 ||
        a.rfind(L"--graw2_restart_wait_pid", 0) == 0)
      continue;
    cmd += L" " + QuoteArgument(a);
  }
  if (!next_script.empty()) {
    cmd += L" " + QuoteArgument(L"--input_script=" + std::filesystem::u8path(next_script).wstring());
  }
  cmd += L" --graw2_restart_wait_pid=" + std::to_wstring(GetCurrentProcessId());
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  const auto dir = exe.parent_path().wstring();
  if (!CreateProcessW(exe.wstring().c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si,
                      &pi)) {
    REXLOG_ERROR("graw2: restart: could not start {} (error {})", exe.string(), GetLastError());
    return false;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  REXLOG_INFO("graw2: restart: started {} (pid {}); this one closes", exe.filename().string(), pi.dwProcessId);
  return true;
#else
  std::error_code ec;
  const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
  if (ec) return false;
  const std::string next_script = REXCVAR_GET(input_script_after_launch);
  std::vector<std::string> args;
  for (const auto& a : OwnArguments()) {
    if (a.rfind("--input_script=", 0) == 0 || a == "--input_script" || a.rfind("--input_script_after_launch", 0) == 0 ||
        a.rfind("--graw2_restart_wait_pid", 0) == 0)
      continue;
    args.push_back(a);
  }
  if (!next_script.empty()) args.push_back("--input_script=" + next_script);
  args.push_back("--graw2_restart_wait_pid=" + std::to_string(getpid()));
  const pid_t pid = Spawn(exe, std::move(args));
  if (pid < 0) {
    REXLOG_ERROR("graw2: restart: could not start {} (error {})", exe.string(), errno);
    return false;
  }
  REXLOG_INFO("graw2: restart: started {} (pid {}); this one closes", exe.filename().string(), pid);
  return true;
#endif
}

// Shader build, front end: the front end compiles ~770 shaders from its HLSL files while it boots (D3DX
// inside the game), so no recipe can hold them. The build starts this program once more, hidden and muted
// (graw2_capture_boot_shaders), lets it boot until it has made no new shader for a while, and its shaders
// land in the store the build then prepares. Waits for it (at most about 4 minutes).
inline void CaptureFrontEndBootShaders() {
#if defined(_WIN32)
  const auto exe = rex::filesystem::GetExecutableFolder() / "graw2.exe";
  std::wstring cmd = QuoteArgument(exe.wstring());
  for (const auto& a : OwnArguments()) {
    if (a.rfind(L"--build_shaders", 0) == 0 || a.rfind(L"--shader_build_progress_file", 0) == 0) continue;
    cmd += L" " + QuoteArgument(a);
  }
  cmd += L" --build_shaders=false --graw2_capture_boot_shaders=true --headless=true"
         L" --audio_mute=true --fullscreen=false --vulkan_offline_pipelines=false";
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  const auto dir = exe.parent_path().wstring();
  const auto start = std::chrono::steady_clock::now();
  if (!CreateProcessW(exe.wstring().c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si,
                      &pi)) {
    REXLOG_ERROR("graw2: shader build: could not start the front end's boot (error {})", GetLastError());
    return;
  }
  if (WaitForSingleObject(pi.hProcess, 300000) == WAIT_TIMEOUT) {
    REXLOG_WARN("graw2: shader build: the front end's boot didn't end, stopping it");
    TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, 10000);
  }
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  REXLOG_INFO("graw2: shader build: front end's boot shaders captured in {:.1f} s (exit code {})",
              std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), code);
#else
  std::vector<std::string> args;
  for (const auto& a : OwnArguments()) {
    if (a.rfind("--build_shaders", 0) == 0 || a.rfind("--shader_build_progress_file", 0) == 0) continue;
    args.push_back(a);
  }
  for (const char* a : {"--build_shaders=false", "--graw2_capture_boot_shaders=true", "--headless=true",
                        "--audio_mute=true", "--fullscreen=false", "--vulkan_offline_pipelines=false"})
    args.push_back(a);
  const auto start = std::chrono::steady_clock::now();
  const pid_t pid = Spawn(rex::filesystem::GetExecutableFolder() / "graw2", std::move(args));
  if (pid < 0) {
    REXLOG_ERROR("graw2: shader build: could not start the front end's boot (error {})", errno);
    return;
  }
  const int code = WaitFor(pid, std::chrono::seconds(300));
  REXLOG_INFO("graw2: shader build: front end's boot shaders captured in {:.1f} s (exit code {})",
              std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), code);
#endif
}

// Shader build (--build_shaders, from the setup): runs the other program (exe name without .exe) with
// this one's arguments and waits for it, so one build covers both programs' shaders (they share the
// title's shader store; each can rebuild only its own image's shaders).
inline void BuildOtherProgramShaders(const std::string& exe_name) {
#if defined(_WIN32)
  const auto exe = rex::filesystem::GetExecutableFolder() / (exe_name + ".exe");
  if (!std::filesystem::exists(exe)) return;
  std::wstring cmd = QuoteArgument(exe.wstring());
  for (const auto& a : OwnArguments()) cmd += L" " + QuoteArgument(a);
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  const auto dir = exe.parent_path().wstring();
  if (!CreateProcessW(exe.wstring().c_str(), buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                      nullptr, dir.c_str(), &si, &pi)) {
    REXLOG_ERROR("graw2: shader build: could not start {} (error {})", exe.string(), GetLastError());
    return;
  }
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  REXLOG_INFO("graw2: shader build: {} finished (exit code {})", exe.filename().string(), code);
#else
  const auto exe = rex::filesystem::GetExecutableFolder() / exe_name;
  std::error_code ec;
  if (!std::filesystem::exists(exe, ec)) return;
  const pid_t pid = Spawn(exe, OwnArguments());
  if (pid < 0) {
    REXLOG_ERROR("graw2: shader build: could not start {} (error {})", exe.string(), errno);
    return;
  }
  REXLOG_INFO("graw2: shader build: {} finished (exit code {})", exe_name, WaitFor(pid, std::chrono::seconds(0)));
#endif
}

}  // namespace graw2
