#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wininet.h>
#include <winhttp.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <share.h>
#include <string>
#include <vector>

#define BOOTSTRAPPER_TITLE "Keyternals Bootstrapper v0.1.3"

#pragma clang diagnostic ignored "-Wdll-attribute-on-redeclaration"
#pragma clang diagnostic ignored "-Winconsistent-dllimport"

static HMODULE real_version;

static FARPROC real_proc(const char* name)
{
	if (!real_version)
	{
		wchar_t path[MAX_PATH];
		GetSystemDirectoryW(path, MAX_PATH);
		wcscat_s(path, L"\\version.dll");
		real_version = LoadLibraryW(path);
	}
	return real_version ? GetProcAddress(real_version, name) : nullptr;
}

#define PROXY(ret, name, params, args) \
	extern "C" __declspec(dllexport) ret WINAPI name params \
	{ \
		using fn_t = ret (WINAPI*) params; \
		static fn_t fn = reinterpret_cast<fn_t>(real_proc(#name)); \
		return fn args; \
	}

PROXY(BOOL, GetFileVersionInfoA, (LPCSTR a, DWORD b, DWORD c, LPVOID d), (a, b, c, d))
PROXY(BOOL, GetFileVersionInfoW, (LPCWSTR a, DWORD b, DWORD c, LPVOID d), (a, b, c, d))
PROXY(BOOL, GetFileVersionInfoExA, (DWORD f, LPCSTR a, DWORD b, DWORD c, LPVOID d), (f, a, b, c, d))
PROXY(BOOL, GetFileVersionInfoExW, (DWORD f, LPCWSTR a, DWORD b, DWORD c, LPVOID d), (f, a, b, c, d))
PROXY(DWORD, GetFileVersionInfoSizeA, (LPCSTR a, LPDWORD b), (a, b))
PROXY(DWORD, GetFileVersionInfoSizeW, (LPCWSTR a, LPDWORD b), (a, b))
PROXY(DWORD, GetFileVersionInfoSizeExA, (DWORD f, LPCSTR a, LPDWORD b), (f, a, b))
PROXY(DWORD, GetFileVersionInfoSizeExW, (DWORD f, LPCWSTR a, LPDWORD b), (f, a, b))
PROXY(DWORD, VerFindFileA, (DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h), (a, b, c, d, e, f, g, h))
PROXY(DWORD, VerFindFileW, (DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h), (a, b, c, d, e, f, g, h))
PROXY(DWORD, VerInstallFileA, (DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPCSTR e, LPCSTR f, LPSTR g, PUINT h), (a, b, c, d, e, f, g, h))
PROXY(DWORD, VerInstallFileW, (DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPCWSTR e, LPCWSTR f, LPWSTR g, PUINT h), (a, b, c, d, e, f, g, h))
PROXY(DWORD, VerLanguageNameA, (DWORD a, LPSTR b, DWORD c), (a, b, c))
PROXY(DWORD, VerLanguageNameW, (DWORD a, LPWSTR b, DWORD c), (a, b, c))
PROXY(BOOL, VerQueryValueA, (LPCVOID a, LPCSTR b, LPVOID* c, PUINT d), (a, b, c, d))
PROXY(BOOL, VerQueryValueW, (LPCVOID a, LPCWSTR b, LPVOID* c, PUINT d), (a, b, c, d))

static std::string cfg_host = "127.0.0.1";
static INTERNET_PORT cfg_port = 8780;
static bool cfg_redirect_all_wininet = true;
static bool cfg_console = true;
static std::string cfg_default_args = "-cluster:public -language:en";
static std::vector<std::string> cfg_redirect_hosts;
static bool cfg_skip_network_test = true;
static bool cfg_developer_mode = true;
static bool cfg_enable_bots = true;
static FILE* log_file;
static CRITICAL_SECTION log_lock;

static void log(const char* fmt, ...)
{
	char buf[2048];
	va_list va;
	va_start(va, fmt);
	vsnprintf(buf, sizeof(buf), fmt, va);
	va_end(va);
	EnterCriticalSection(&log_lock);
	if (cfg_console)
	{
		fputs(buf, stdout);
		fputc('\n', stdout);
		fflush(stdout);
	}
	if (log_file)
	{
		fputs(buf, log_file);
		fputc('\n', log_file);
		fflush(log_file);
	}
	LeaveCriticalSection(&log_lock);
}

static std::string narrow(const wchar_t* w)
{
	if (!w) return {};
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	std::string s(n > 0 ? n - 1 : 0, '\0');
	if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
	return s;
}

static std::wstring widen(const std::string& s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
	std::wstring w(n > 0 ? n - 1 : 0, L'\0');
	if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
	return w;
}

static bool should_redirect(const std::string& host)
{
	std::string h = host;
	for (auto& c : h) c = (char)tolower((unsigned char)c);
	for (const auto& pat : cfg_redirect_hosts)
	{
		if (!pat.empty() && h.find(pat) != std::string::npos)
			return true;
	}
	return false;
}

static std::string game_dir()
{
	char path[MAX_PATH];
	GetModuleFileNameA(nullptr, path, MAX_PATH);
	if (char* slash = strrchr(path, '\\')) slash[1] = '\0';
	return path;
}

static void load_config()
{
	const std::string ini = game_dir() + "Keyternals.ini";
	if (GetFileAttributesA(ini.c_str()) == INVALID_FILE_ATTRIBUTES)
	{
		WritePrivateProfileStringA("Server", "Host", "127.0.0.1", ini.c_str());
		WritePrivateProfileStringA("Server", "Port", "8780", ini.c_str());
		WritePrivateProfileStringA("Server", "RedirectAllWinINet", "1", ini.c_str());
		WritePrivateProfileStringA("Server", "RedirectHosts", "amazingeternals.com,digitalextremes.com,amazonaws.com,localhost", ini.c_str());
		WritePrivateProfileStringA("Game", "Cluster", "public", ini.c_str());
		WritePrivateProfileStringA("Game", "Language", "en", ini.c_str());
		WritePrivateProfileStringA("Game", "Graphics", "auto", ini.c_str());
		WritePrivateProfileStringA("Game", "ExtraArgs", "", ini.c_str());
		WritePrivateProfileStringA("Game", "SkipNetworkTest", "1", ini.c_str());
		WritePrivateProfileStringA("Game", "DeveloperMode", "1", ini.c_str());
		WritePrivateProfileStringA("Game", "EnableBots", "1", ini.c_str());
		WritePrivateProfileStringA("Debug", "Console", "1", ini.c_str());
	}
	char buf[1024];
	cfg_default_args.clear();
	GetPrivateProfileStringA("Game", "Cluster", "public", buf, sizeof(buf), ini.c_str());
	if (*buf) cfg_default_args += std::string(" -cluster:") + buf;
	cfg_skip_network_test = GetPrivateProfileIntA("Game", "SkipNetworkTest", 1, ini.c_str()) != 0;
	cfg_developer_mode = GetPrivateProfileIntA("Game", "DeveloperMode", 1, ini.c_str()) != 0;
	cfg_enable_bots = GetPrivateProfileIntA("Game", "EnableBots", 1, ini.c_str()) != 0;
	GetPrivateProfileStringA("Game", "Language", "en", buf, sizeof(buf), ini.c_str());
	if (*buf) cfg_default_args += std::string(" -language:") + buf;
	GetPrivateProfileStringA("Game", "Graphics", "auto", buf, sizeof(buf), ini.c_str());
	const std::string gfx = buf;
	if (_stricmp(gfx.c_str(), "dx9") == 0) cfg_default_args += " -dx10:0 -dx11:0";
	else if (_stricmp(gfx.c_str(), "dx10") == 0) cfg_default_args += " -dx10:1 -dx11:0";
	else if (_stricmp(gfx.c_str(), "dx11") == 0) cfg_default_args += " -dx10:0 -dx11:1";
	GetPrivateProfileStringA("Game", "ExtraArgs", "", buf, sizeof(buf), ini.c_str());
	if (*buf) cfg_default_args += std::string(" ") + buf;
	GetPrivateProfileStringA("Game", "DefaultArgs", "", buf, sizeof(buf), ini.c_str());
	if (*buf) cfg_default_args += std::string(" ") + buf;
	GetPrivateProfileStringA("Server", "Host", "127.0.0.1", buf, sizeof(buf), ini.c_str());
	cfg_host = buf;
	cfg_port = (INTERNET_PORT)GetPrivateProfileIntA("Server", "Port", 8780, ini.c_str());
	cfg_redirect_all_wininet = GetPrivateProfileIntA("Server", "RedirectAllWinINet", 1, ini.c_str()) != 0;
	cfg_console = GetPrivateProfileIntA("Debug", "Console", 1, ini.c_str()) != 0;
	GetPrivateProfileStringA("Server", "RedirectHosts", "amazingeternals.com,digitalextremes.com,amazonaws.com,localhost", buf, sizeof(buf), ini.c_str());
	std::string list = buf, cur;
	for (char c : list + ",")
	{
		if (c == ',')
		{
			if (!cur.empty()) cfg_redirect_hosts.push_back(cur);
			cur.clear();
		}
		else if (c != ' ')
		{
			cur += (char)tolower((unsigned char)c);
		}
	}
}

static decltype(&InternetConnectA) og_InternetConnectA;
static decltype(&InternetConnectW) og_InternetConnectW;
static decltype(&HttpOpenRequestA) og_HttpOpenRequestA;
static decltype(&HttpOpenRequestW) og_HttpOpenRequestW;

// server is plain HTTP, HTTPS is turned off on redirected requests
static constexpr DWORD insecure_flags_mask = ~(DWORD)(INTERNET_FLAG_SECURE);

static HINTERNET WINAPI hk_InternetConnectA(HINTERNET inet, LPCSTR host, INTERNET_PORT port, LPCSTR user, LPCSTR pass, DWORD service, DWORD flags, DWORD_PTR ctx)
{
	if (host && (cfg_redirect_all_wininet || should_redirect(host)))
	{
		log("[wininet] connect %s:%u -> %s:%u", host, port, cfg_host.c_str(), cfg_port);
		return og_InternetConnectA(inet, cfg_host.c_str(), cfg_port, user, pass, service, flags & insecure_flags_mask, ctx);
	}
	log("[wininet] connect %s:%u (passthrough)", host ? host : "(null)", port);
	return og_InternetConnectA(inet, host, port, user, pass, service, flags, ctx);
}

static HINTERNET WINAPI hk_InternetConnectW(HINTERNET inet, LPCWSTR host, INTERNET_PORT port, LPCWSTR user, LPCWSTR pass, DWORD service, DWORD flags, DWORD_PTR ctx)
{
	const std::string h = narrow(host);
	if (host && (cfg_redirect_all_wininet || should_redirect(h)))
	{
		log("[wininet] connect %s:%u -> %s:%u", h.c_str(), port, cfg_host.c_str(), cfg_port);
		static const std::wstring whost = widen(cfg_host);
		return og_InternetConnectW(inet, whost.c_str(), cfg_port, user, pass, service, flags & insecure_flags_mask, ctx);
	}
	log("[wininet] connect %s:%u (passthrough)", h.c_str(), port);
	return og_InternetConnectW(inet, host, port, user, pass, service, flags, ctx);
}

static HINTERNET WINAPI hk_HttpOpenRequestA(HINTERNET conn, LPCSTR verb, LPCSTR object, LPCSTR version, LPCSTR referrer, LPCSTR* accept, DWORD flags, DWORD_PTR ctx)
{
	log("[wininet] %s %s", verb ? verb : "GET", object ? object : "/");
	flags &= insecure_flags_mask;
	return og_HttpOpenRequestA(conn, verb, object, version, referrer, accept, flags, ctx);
}

static HINTERNET WINAPI hk_HttpOpenRequestW(HINTERNET conn, LPCWSTR verb, LPCWSTR object, LPCWSTR version, LPCWSTR referrer, LPCWSTR* accept, DWORD flags, DWORD_PTR ctx)
{
	log("[wininet] %s %s", verb ? narrow(verb).c_str() : "GET", object ? narrow(object).c_str() : "/");
	flags &= insecure_flags_mask;
	return og_HttpOpenRequestW(conn, verb, object, version, referrer, accept, flags, ctx);
}

static decltype(&WinHttpConnect) og_WinHttpConnect;
static decltype(&WinHttpOpenRequest) og_WinHttpOpenRequest;
// HTTPS is only turned off on connections that were redirected
static HINTERNET redirected_winhttp_conns[64];

static HINTERNET WINAPI hk_WinHttpConnect(HINTERNET session, LPCWSTR host, INTERNET_PORT port, DWORD reserved)
{
	const std::string h = narrow(host);
	if (should_redirect(h))
	{
		log("[winhttp] connect %s:%u -> %s:%u", h.c_str(), port, cfg_host.c_str(), cfg_port);
		static const std::wstring whost = widen(cfg_host);
		HINTERNET conn = og_WinHttpConnect(session, whost.c_str(), cfg_port, reserved);
		for (auto& slot : redirected_winhttp_conns)
		{
			if (!slot) { slot = conn; break; }
		}
		return conn;
	}
	log("[winhttp] connect %s:%u (passthrough)", h.c_str(), port);
	return og_WinHttpConnect(session, host, port, reserved);
}

static HINTERNET WINAPI hk_WinHttpOpenRequest(HINTERNET conn, LPCWSTR verb, LPCWSTR object, LPCWSTR version, LPCWSTR referrer, LPCWSTR* accept, DWORD flags)
{
	for (auto slot : redirected_winhttp_conns)
	{
		if (slot && slot == conn)
		{
			flags &= ~(DWORD)WINHTTP_FLAG_SECURE;
			break;
		}
	}
	log("[winhttp] %s %s", verb ? narrow(verb).c_str() : "GET", object ? narrow(object).c_str() : "/");
	return og_WinHttpOpenRequest(conn, verb, object, version, referrer, accept, flags);
}

static decltype(&getaddrinfo) og_getaddrinfo;

static INT WSAAPI hk_getaddrinfo(PCSTR node, PCSTR service, const ADDRINFOA* hints, PADDRINFOA* res)
{
	if (node && should_redirect(node))
	{
		log("[dns] %s -> %s", node, cfg_host.c_str());
		return og_getaddrinfo(cfg_host.c_str(), service, hints, res);
	}
	return og_getaddrinfo(node, service, hints, res);
}

// IRC resolves its host with the old API
static decltype(&gethostbyname) og_gethostbyname;

static hostent* WSAAPI hk_gethostbyname(const char* name)
{
	if (name && should_redirect(name))
	{
		log("[dns] %s -> %s", name, cfg_host.c_str());
		return og_gethostbyname(cfg_host.c_str());
	}
	return og_gethostbyname(name);
}

// ordinal: for imports by number, as WS2_32 often is
static decltype(&connect) og_connect;

// shows where IRC goes, the game logs only that it failed
static int WSAAPI hk_connect(SOCKET s, const sockaddr* name, int len)
{
	if (name && name->sa_family == AF_INET)
	{
		auto in = reinterpret_cast<const sockaddr_in*>(name);
		const unsigned port = (in->sin_port & 0xFF) << 8 | in->sin_port >> 8;
		if (port >= 6665 && port <= 6699)
		{
			auto ip = reinterpret_cast<const uint8_t*>(&in->sin_addr);
			log("[irc] connect %u.%u.%u.%u:%u", ip[0], ip[1], ip[2], ip[3], port);
		}
	}
	return og_connect(s, name, len);
}

template <typename T>
static bool patch_iat(HMODULE mod, const char* dll, const char* func, T hook, T* original, WORD ordinal = 0)
{
	auto base = reinterpret_cast<uint8_t*>(mod);
	auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
	auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
	auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if (!dir.VirtualAddress) return false;
	for (auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp)
	{
		if (_stricmp(reinterpret_cast<const char*>(base + imp->Name), dll) != 0) continue;
		auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
		auto addrs = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
		for (; names->u1.AddressOfData; ++names, ++addrs)
		{
			if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))
			{
				if (!ordinal || IMAGE_ORDINAL(names->u1.Ordinal) != ordinal) continue;
			}
			else if (strcmp(reinterpret_cast<const char*>(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name), func) != 0) continue;
			DWORD old;
			VirtualProtect(&addrs->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
			*original = reinterpret_cast<T>(addrs->u1.Function);
			addrs->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
			VirtualProtect(&addrs->u1.Function, sizeof(void*), old, &old);
			return true;
		}
	}
	return false;
}

static void apply_default_args()
{
	HMODULE ucrt = GetModuleHandleW(L"ucrtbase.dll");
	auto p_acmdln = ucrt ? reinterpret_cast<char** (__cdecl*)()>(GetProcAddress(ucrt, "__p__acmdln")) : nullptr;
	auto p_wcmdln = ucrt ? reinterpret_cast<wchar_t** (__cdecl*)()>(GetProcAddress(ucrt, "__p__wcmdln")) : nullptr;
	if (!p_acmdln || !*p_acmdln())
	{
		log("Could not find the UCRT command line; default arguments not applied");
		return;
	}
	std::string cmd = *p_acmdln();
	std::string added;
	size_t i = 0;
	while (i < cfg_default_args.size())
	{
		size_t end = cfg_default_args.find(' ', i);
		if (end == std::string::npos) end = cfg_default_args.size();
		const std::string arg = cfg_default_args.substr(i, end - i);
		i = end + 1;
		if (arg.empty()) continue;
		const std::string sw = arg.substr(0, arg.find(':'));
		if (cmd.find(sw) == std::string::npos)
		{
			cmd += " " + arg;
			added += " " + arg;
		}
	}
	if (added.empty()) return;
	*p_acmdln() = _strdup(cmd.c_str());
	if (p_wcmdln) *p_wcmdln() = _wcsdup(widen(cmd).c_str());
	log("Added default arguments:%s", added.c_str());
}

// offsets for 2017.08.30.12.59 (buildId 1323695)
static constexpr uintptr_t select_web_server_rva = 0x572D80;
static constexpr uint8_t select_web_server_bytes[] = {
	0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x50, 0x48,
};
static char web_server_url[32];

static char* hk_select_web_server(void*, char* out)
{
	const size_t len = strlen(web_server_url);
	memcpy(out, web_server_url, len + 1);
	// 31 minus the length in its last byte
	out[31] = static_cast<char>(31 - len);
	return out;
}

static bool write_abs_jump(void* at, void* to)
{
	uint8_t jmp[14] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
	memcpy(jmp + 6, &to, sizeof(to));
	DWORD old;
	if (!VirtualProtect(at, sizeof(jmp), PAGE_EXECUTE_READWRITE, &old)) return false;
	memcpy(at, jmp, sizeof(jmp));
	VirtualProtect(at, sizeof(jmp), old, &old);
	FlushInstructionCache(GetCurrentProcess(), at, sizeof(jmp));
	return true;
}

static void redirect_web_server(HMODULE exe)
{
	int n = snprintf(web_server_url, sizeof(web_server_url), "http://%s:%u/api/", cfg_host.c_str(), cfg_port);
	if (n <= 0 || n > 31)
		n = snprintf(web_server_url, sizeof(web_server_url), "http://%s:%u/", cfg_host.c_str(), cfg_port);
	if (n <= 0 || n > 31)
	{
		log("  game API           NOT PATCHED (http://%s:%u/ is longer than 31 characters)", cfg_host.c_str(), cfg_port);
		return;
	}
	auto target = reinterpret_cast<uint8_t*>(exe) + select_web_server_rva;
	if (memcmp(target, select_web_server_bytes, sizeof(select_web_server_bytes)) != 0)
	{
		log("  game API           NOT PATCHED (unexpected game build)");
		return;
	}
	log("  game API           %s", write_abs_jump(target, reinterpret_cast<void*>(&hk_select_web_server)) ? web_server_url : "NOT PATCHED");
	log("  WebUI              http://%s:%u/webui/", cfg_host.c_str(), cfg_port);
}

// gFlashMgr:GetConfigBool ignores EE.cfg for these keys, so its Lua binding slot is swapped for a hook that answers them
static constexpr uintptr_t get_config_bool_slot_rva = 0x1C63988;
static constexpr uintptr_t get_config_bool_rva = 0x815E90;
static constexpr uintptr_t lua_tolstring_rva = 0x244E60;
static constexpr uintptr_t lua_pushboolean_rva = 0x2437E0;
// set to 1 in this build and never written. While set, AI capacity is 0 and SetupTeamAI adds no bots
static constexpr uintptr_t ai_disabled_rva = 0x1C9FDE8;

using lua_cfunction = int (*)(void*);
using lua_tolstring_fn = const char* (*)(void*, int, size_t*);
using lua_pushboolean_fn = void (*)(void*, int);
static lua_cfunction og_get_config_bool;
static lua_tolstring_fn game_lua_tolstring;
static lua_pushboolean_fn game_lua_pushboolean;
static constexpr uintptr_t luaL_loadbuffer_rva = 0x23DC10;
static constexpr uintptr_t luaD_pcall_rva = 0x23AAD0;
static constexpr uintptr_t f_call_rva = 0x235980;
static constexpr uintptr_t get_replay_files_slot_rva = 0x1CA3F78;
static constexpr uintptr_t get_replay_files_rva = 0xDAC1C0;

using luaL_loadbuffer_fn = int (*)(void*, const char*, size_t, const char*);
using luaD_pcall_fn = int (*)(void*, void*, void*, ptrdiff_t, ptrdiff_t);
static luaL_loadbuffer_fn game_luaL_loadbuffer;
static luaD_pcall_fn game_luaD_pcall;
static void* game_f_call;

static const char os_library[] = R"lua(
local env = ... or _G
if rawget(env, "SearchForReplays") ~= nil and rawget(env, "keyternals_patched") == nil then pcall(function()
	rawset(env, "keyternals_patched", true)
	local T, flash, utilities = env._T, env.gFlashMgr, env.require("EE.Interface.Utilities")
	-- Replays closed its own movie, which left the main menu hidden
	local function back()
		if T.SetProgressionBoardVisibility then T.SetProgressionBoardVisibility(true) end
		if T.SetAdvanceToNodeVisible then T.SetAdvanceToNodeVisible(true) end
		T.GoToPreviousScreen()
	end
	rawset(env, "Close", back)
	rawset(env, "onKeyDown_MENU_CANCEL", back)
	-- playback crashes decoding the recorded initial state
	rawset(env, "gFlashMgr", setmetatable({
		CloseAllMovies = function() end,
		ExecuteToolMenuCommand = function() utilities.ShowMessage("Replay playback is not supported yet.", nil, nil, true) end
	}, { __index = function(_, k)
		local v = flash[k]
		if type(v) == "function" then return function(_, ...) return v(flash, ...) end end
		return v
	end }))
end) end
if rawget(env, "os") ~= nil then return false end
local function num(v, default) return tonumber(v) or default end
local os = {}
function os.time(t)
	if type(t) ~= "table" then return 0 end
	return { year = num(t.year, 1970), month = num(t.month, 1), day = num(t.day, 1), hour = num(t.hour, 12), min = num(t.min, 0), sec = num(t.sec, 0) }
end
function os.date(format, t)
	if type(t) ~= "table" then t = os.time({}) end
	local fields = {
		Y = string.format("%04d", t.year), m = string.format("%02d", t.month), d = string.format("%02d", t.day),
		H = string.format("%02d", t.hour), M = string.format("%02d", t.min), S = string.format("%02d", t.sec), ["%"] = "%"
	}
	return (string.gsub(string.gsub(format or "%Y-%m-%d %H:%M:%S", "^!", ""), "%%(.)", function(c) return fields[c] end))
end
function os.clock() return 0 end
rawset(env, "os", os)
return true
)lua";

static void* caller_environment(void* L)
{
	char* ci = *reinterpret_cast<char**>(static_cast<char*>(L) + 40) - 40;
	char* func = *reinterpret_cast<char**>(ci + 8);
	if (!func || *reinterpret_cast<int*>(func + 8) != 6) return nullptr;
	char* closure = *reinterpret_cast<char**>(func);
	if (closure[10] != 0) return nullptr;
	return *reinterpret_cast<void**>(closure + 24);
}

// lua_pcall is inlined in this build, so the chunk is run through luaD_pcall the same way luaB_pcall does it - reminds me a lot of something i've seen with their other spaghetti coded game
// runs a chunk with one argument (a 16 byte stack value, or nil); 1 if it returned true, 0 if not, -1 on error
static int run_lua_chunk(void* L, const char* src, size_t len, const char* name, const void* arg)
{
	auto field = [L](size_t offset) -> char*& { return *reinterpret_cast<char**>(static_cast<char*>(L) + offset); };
	const ptrdiff_t saved_top = field(16) - field(64);
	int result = -1;
	if (game_luaL_loadbuffer(L, src, len, name) == 0)
	{
		char* slot = field(16);
		if (arg) memcpy(slot, arg, 16);
		else *reinterpret_cast<int*>(slot + 8) = 0;
		field(16) += 16;
		struct { char* func; int nresults; } call = { field(16) - 32, 1 };
		if (game_luaD_pcall(L, game_f_call, &call, call.func - field(64), 0) == 0)
			result = *reinterpret_cast<int*>(field(16) - 16 + 8) == 1 && *reinterpret_cast<int*>(field(16) - 16) != 0;
	}
	field(16) = field(64) + saved_top;
	return result;
}

static void install_os_library(void* L)
{
	void* env = caller_environment(L);
	struct { void* value; int tt; int pad; } arg = { env, env ? 5 : 0, 0 };
	const int r = run_lua_chunk(L, os_library, sizeof(os_library) - 1, "=keyternals_os", &arg);
	if (r < 0) log("[lua] os library failed to load");
	else if (r) log("[lua] os library added to %s", env ? "the calling script's environment" : "the globals");
}

static lua_cfunction og_get_replay_files;

// Replays.lua calls this right before it uses os
static int hk_get_replay_files(void* L)
{
	install_os_library(L);
	return og_get_replay_files(L);
}

static int hk_get_config_bool(void* L)
{
	// arg 1 is gFlashMgr object, arg 2 is the key
	const char* key = game_lua_tolstring(L, 2, nullptr);
	if (key)
	{
		if ((cfg_skip_network_test && strcmp(key, "Keystone.SkipAnalyzeNetwork") == 0) ||
			(cfg_developer_mode && strcmp(key, "Engine.DeveloperMode") == 0))
		{
			game_lua_pushboolean(L, 1);
			return 1;
		}
	}
	return og_get_config_bool(L);
}

static bool write_protected(void* at, const void* data, size_t len)
{
	DWORD old;
	if (!VirtualProtect(at, len, PAGE_READWRITE, &old)) return false;
	memcpy(at, data, len);
	VirtualProtect(at, len, old, &old);
	return true;
}

static void patch_config_overrides(HMODULE exe)
{
	auto base = reinterpret_cast<uint8_t*>(exe);
	if (!cfg_skip_network_test && !cfg_developer_mode)
	{
		log("  config overrides   off");
		return;
	}
	auto slot = reinterpret_cast<lua_cfunction*>(base + get_config_bool_slot_rva);
	if (*slot != reinterpret_cast<lua_cfunction>(base + get_config_bool_rva))
	{
		log("  config overrides   NOT PATCHED (unexpected game build)");
		return;
	}
	og_get_config_bool = *slot;
	game_lua_tolstring = reinterpret_cast<lua_tolstring_fn>(base + lua_tolstring_rva);
	game_lua_pushboolean = reinterpret_cast<lua_pushboolean_fn>(base + lua_pushboolean_rva);
	const lua_cfunction hook = &hk_get_config_bool;
	if (!write_protected(slot, &hook, sizeof(hook)))
	{
		log("  config overrides   NOT PATCHED (cannot write)");
		return;
	}
	log("  network test       %s", cfg_skip_network_test ? "skipped" : "enabled");
	log("  developer mode     %s", cfg_developer_mode ? "on" : "off");
}

static void add_lua_os_library(HMODULE exe)
{
	auto base = reinterpret_cast<uint8_t*>(exe);
	auto slot = reinterpret_cast<lua_cfunction*>(base + get_replay_files_slot_rva);
	if (*slot != reinterpret_cast<lua_cfunction>(base + get_replay_files_rva))
	{
		log("  lua os library     NOT ADDED (unexpected game build)");
		return;
	}
	og_get_replay_files = *slot;
	game_luaL_loadbuffer = reinterpret_cast<luaL_loadbuffer_fn>(base + luaL_loadbuffer_rva);
	game_luaD_pcall = reinterpret_cast<luaD_pcall_fn>(base + luaD_pcall_rva);
	game_f_call = base + f_call_rva;
	const lua_cfunction hook = &hk_get_replay_files;
	log("  lua os library     %s", write_protected(slot, &hook, sizeof(hook)) ? "on" : "NOT ADDED (cannot write)");
}

static void enable_bots(HMODULE exe)
{
	if (!cfg_enable_bots)
	{
		log("  bots               off");
		return;
	}
	auto flag = reinterpret_cast<uint8_t*>(exe) + ai_disabled_rva;
	if (*flag != 1)
	{
		log("  bots               NOT PATCHED (unexpected game build)");
		return;
	}
	const uint8_t zero = 0;
	log("  bots               %s", write_protected(flag, &zero, 1) ? "enabled" : "NOT PATCHED (cannot write)");
}

static constexpr uintptr_t irc_use_tls_default_rva = 0x1C50A98;

// the game only offers RC4-MD5 over TLS, which nothing accepts anymore, so IRC goes plain on 6665-6669
static void use_plain_irc(HMODULE exe)
{
	auto flag = reinterpret_cast<uint8_t*>(exe) + irc_use_tls_default_rva;
	if (*flag != 1)
	{
		log("  plain IRC          NOT PATCHED (unexpected game build)");
		return;
	}
	// the static initializer copies this default after DllMain
	const uint8_t zero = 0;
	log("  plain IRC          %s", write_protected(flag, &zero, 1) ? "on" : "NOT PATCHED (cannot write)");
}

static constexpr uintptr_t stats_upload_branch_rva = 0x57B829;
static constexpr uint8_t stats_upload_branch_bytes[] = { 0x75, 0x11 };

static void block_stats_upload(HMODULE exe)
{
	auto at = reinterpret_cast<uint8_t*>(exe) + stats_upload_branch_rva;
	if (memcmp(at, stats_upload_branch_bytes, sizeof(stats_upload_branch_bytes)) != 0)
	{
		log("  stats upload       NOT BLOCKED (unexpected game build)");
		return;
	}
	const uint8_t nops[] = { 0x90, 0x90 };
	DWORD old;
	if (!VirtualProtect(at, sizeof(nops), PAGE_EXECUTE_READWRITE, &old))
	{
		log("  stats upload       NOT BLOCKED (cannot write)");
		return;
	}
	memcpy(at, nops, sizeof(nops));
	VirtualProtect(at, sizeof(nops), old, &old);
	FlushInstructionCache(GetCurrentProcess(), at, sizeof(nops));
	log("  stats upload       blocked");
}

static constexpr uintptr_t profile_cache_branch_rva = 0xFE2D68;
static constexpr uint8_t profile_cache_branch_bytes[] = { 0x0F, 0x85, 0xB5, 0x00, 0x00, 0x00 };

static void refresh_profile_cache(HMODULE exe)
{
	auto at = reinterpret_cast<uint8_t*>(exe) + profile_cache_branch_rva;
	if (memcmp(at, profile_cache_branch_bytes, sizeof(profile_cache_branch_bytes)) != 0)
	{
		log("  profile refresh    NOT PATCHED (unexpected game build)");
		return;
	}
	const uint8_t jmp[] = { 0xE9, 0xB6, 0x00, 0x00, 0x00, 0x90 };
	DWORD old;
	if (!VirtualProtect(at, sizeof(jmp), PAGE_EXECUTE_READWRITE, &old))
	{
		log("  profile refresh    NOT PATCHED (cannot write)");
		return;
	}
	memcpy(at, jmp, sizeof(jmp));
	VirtualProtect(at, sizeof(jmp), old, &old);
	FlushInstructionCache(GetCurrentProcess(), at, sizeof(jmp));
	log("  profile refresh    always");
}

// the news title field is multiline, so a long title wrapped over the description, only useful if your username is xXx_Sup3rSl4yer_xXx or sth like that
static const char news_title_fit[] = R"lua(
local movie = ...
local p = "NewsPanel.NewsStack.Front.Title"
movie:SetVariable(p, "multiline", false)
movie:SetVariable(p, "wordWrap", false)
-- Scaleform extension, shrinks the font until the text fits the box
movie:SetVariable(p, "textAutoSize", "shrink")
return true
)lua";

// the chat eats the first Enter after it opens, a guard meant for the Enter that opens it in a match,
// so opened with the mouse it took two presses to send
static const char chat_enter_fix[] = R"lua(
local env = ...
if env == nil or rawget(env, "keyternals_chat_patched") ~= nil then return false end
local original, movie = rawget(env, "onRawInputEvent"), rawget(env, "mMovie")
if type(original) ~= "function" or movie == nil then return false end
rawset(env, "keyternals_chat_patched", true)
local field = "ChatWindow.MessageBox.InputField"
rawset(env, "onRawInputEvent", function(a, value, down, ...)
	original(a, value, down, ...)
	-- text still there: the guard ate this press, the second call sends it
	if down ~= "0" and type(value) == "string" and string.find(value, "_ENTER") ~= nil
		and movie:GetActiveEntity() == "InputField" and movie:GetVariable(field, "text") ~= "" then
		original(a, value, down, ...)
	end
end)
return true
)lua";

static constexpr uintptr_t set_localized_slot_rva = 0x1C63E48;
static constexpr uintptr_t set_localized_rva = 0x810DD0;
static lua_cfunction og_set_localized;

static int hk_set_localized(void* L)
{
	const int results = og_set_localized(L);
	const char* path = game_lua_tolstring(L, 2, nullptr);
	if (path && strcmp(path, "NewsPanel.NewsStack.Front.Title.text") == 0)
	{
		const void* movie = *reinterpret_cast<char**>(static_cast<char*>(L) + 24);
		if (run_lua_chunk(L, news_title_fit, sizeof(news_title_fit) - 1, "=keyternals_news", movie) < 0)
			log("[lua] news title fit failed");
	}
	else if (path && strcmp(path, "ChatWindow.MessageBox.MessageType.text") == 0)
	{
		void* env = caller_environment(L);
		struct { void* value; int tt; int pad; } arg = { env, env ? 5 : 0, 0 };
		const int r = run_lua_chunk(L, chat_enter_fix, sizeof(chat_enter_fix) - 1, "=keyternals_chat", &arg);
		if (r < 0) log("[lua] chat Enter fix failed");
		else if (r) log("[lua] chat Enter fix added");
	}
	return results;
}

static void fit_news_title(HMODULE exe)
{
	auto base = reinterpret_cast<uint8_t*>(exe);
	auto slot = reinterpret_cast<lua_cfunction*>(base + set_localized_slot_rva);
	if (*slot != reinterpret_cast<lua_cfunction>(base + set_localized_rva))
	{
		log("  news title fit     NOT PATCHED (unexpected game build)");
		return;
	}
	og_set_localized = *slot;
	game_lua_tolstring = reinterpret_cast<lua_tolstring_fn>(base + lua_tolstring_rva);
	game_luaL_loadbuffer = reinterpret_cast<luaL_loadbuffer_fn>(base + luaL_loadbuffer_rva);
	game_luaD_pcall = reinterpret_cast<luaD_pcall_fn>(base + luaD_pcall_rva);
	game_f_call = base + f_call_rva;
	const lua_cfunction hook = &hk_set_localized;
	log("  news title fit     %s", write_protected(slot, &hook, sizeof(hook)) ? "on" : "NOT PATCHED (cannot write)");
}

static constexpr uintptr_t sync_notifications_slot_rva = 0x1CA3C38;
static constexpr uintptr_t sync_notifications_rva = 0xDC9880;
static constexpr uintptr_t swig_convert_ptr_rva = 0x81EB90;
static constexpr uintptr_t profile_swig_type_rva = 0x1D570C8;
static constexpr uintptr_t sync_decks_rva = 0xFDFDA0;
static constexpr size_t sync_inventory_vtable_offset = 416;

using swig_convert_ptr_fn = int (*)(void*, int, void**, void*, int);
using profile_sync_fn = void (*)(void*, void**);
static lua_cfunction og_sync_notifications;
static swig_convert_ptr_fn game_swig_convert_ptr;
static void** profile_swig_type;
static profile_sync_fn game_sync_decks;
static ULONGLONG last_inventory_sync;

static int hk_sync_notifications(void* L)
{
	void* profile = nullptr;
	const ULONGLONG now = GetTickCount64();
	if (now - last_inventory_sync >= 3000 && game_swig_convert_ptr(L, 1, &profile, *profile_swig_type, 0) >= 0 && profile)
	{
		last_inventory_sync = now;
		void* no_callback = nullptr;
		auto sync_inventory = *reinterpret_cast<profile_sync_fn*>(*static_cast<char**>(profile) + sync_inventory_vtable_offset);
		sync_inventory(profile, &no_callback);
		game_sync_decks(profile, &no_callback);
	}
	return og_sync_notifications(L);
}

static void sync_inventory_with_notifications(HMODULE exe)
{
	auto base = reinterpret_cast<uint8_t*>(exe);
	auto slot = reinterpret_cast<lua_cfunction*>(base + sync_notifications_slot_rva);
	if (*slot != reinterpret_cast<lua_cfunction>(base + sync_notifications_rva))
	{
		log("  inventory refresh  NOT PATCHED (unexpected game build)");
		return;
	}
	og_sync_notifications = *slot;
	game_swig_convert_ptr = reinterpret_cast<swig_convert_ptr_fn>(base + swig_convert_ptr_rva);
	profile_swig_type = reinterpret_cast<void**>(base + profile_swig_type_rva);
	game_sync_decks = reinterpret_cast<profile_sync_fn>(base + sync_decks_rva);
	const lua_cfunction hook = &hk_sync_notifications;
	log("  inventory refresh  %s", write_protected(slot, &hook, sizeof(hook)) ? "with notifications" : "NOT PATCHED (cannot write)");
}

#define HOOK(dll, name) \
	log("  %-20s %s", #name, patch_iat(exe, dll, #name, &hk_##name, &og_##name) ? "hooked" : "NOT FOUND")

static bool is_game_image(HMODULE exe)
{
	auto base = reinterpret_cast<uint8_t*>(exe);
	auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
	return nt->OptionalHeader.SizeOfImage > get_replay_files_slot_rva + sizeof(void*);
}

static const char* exception_name(DWORD code)
{
	switch (code)
	{
	case EXCEPTION_ACCESS_VIOLATION: return "access violation";
	case EXCEPTION_IN_PAGE_ERROR: return "in-page error";
	case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
	case EXCEPTION_PRIV_INSTRUCTION: return "privileged instruction";
	case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer divide by zero";
	case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
	case STATUS_HEAP_CORRUPTION: return "heap corruption";
	default: return nullptr;
	}
}

static std::string describe_address(DWORD64 address)
{
	HMODULE mod = nullptr;
	char path[MAX_PATH];
	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(address), &mod) && GetModuleFileNameA(mod, path, MAX_PATH))
	{
		const char* name = strrchr(path, '\\');
		char buf[MAX_PATH + 32];
		snprintf(buf, sizeof(buf), "%s+0x%llX", name ? name + 1 : path, address - reinterpret_cast<DWORD64>(mod));
		return buf;
	}
	char buf[32];
	snprintf(buf, sizeof(buf), "0x%016llX", address);
	return buf;
}

static bool read_stack_slot(DWORD64 address, DWORD64* out)
{
	__try
	{
		*out = *reinterpret_cast<DWORD64*>(address);
		return true;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		return false;
	}
}

static LONG crash_traces;
static LONG WINAPI trace_crash(EXCEPTION_POINTERS* ep)
{
	static thread_local bool tracing;
	const DWORD code = ep->ExceptionRecord->ExceptionCode;
	const char* name = exception_name(code);
	if (!name || tracing || InterlockedIncrement(&crash_traces) > 3) return EXCEPTION_CONTINUE_SEARCH;
	tracing = true;
	CONTEXT ctx = *ep->ContextRecord;
	log("[crash] %s (0x%08lX) at %s", name, code, describe_address(ctx.Rip).c_str());
	if (code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2)
	{
		const ULONG_PTR kind = ep->ExceptionRecord->ExceptionInformation[0];
		log("[crash] %s 0x%016llX", kind == 1 ? "writing" : kind == 8 ? "executing" : "reading",
			static_cast<unsigned long long>(ep->ExceptionRecord->ExceptionInformation[1]));
	}
	log("[crash] rax=%016llX rbx=%016llX rcx=%016llX rdx=%016llX", ctx.Rax, ctx.Rbx, ctx.Rcx, ctx.Rdx);
	log("[crash] rsi=%016llX rdi=%016llX rbp=%016llX rsp=%016llX", ctx.Rsi, ctx.Rdi, ctx.Rbp, ctx.Rsp);
	log("[crash] r8 =%016llX r9 =%016llX r10=%016llX r11=%016llX", ctx.R8, ctx.R9, ctx.R10, ctx.R11);
	log("[crash] r12=%016llX r13=%016llX r14=%016llX r15=%016llX", ctx.R12, ctx.R13, ctx.R14, ctx.R15);
	log("[crash] stack:");
	for (int frame = 0; frame < 48 && ctx.Rip; ++frame)
	{
		log("[crash]   #%-2d %s", frame, describe_address(ctx.Rip).c_str());
		DWORD64 image_base = 0;
		PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(ctx.Rip, &image_base, nullptr);
		if (entry)
		{
			void* handler_data = nullptr;
			DWORD64 establisher = 0;
			RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, ctx.Rip, entry, &ctx, &handler_data, &establisher, nullptr);
		}
		else
		{
			if (!read_stack_slot(ctx.Rsp, &ctx.Rip)) break;
			ctx.Rsp += 8;
		}
	}
	tracing = false;
	return EXCEPTION_CONTINUE_SEARCH;
}

// above 1 only in private builds, gives the log and console their own name
static int instance = 1;

static std::string log_name(const char* kind)
{
	return game_dir() + "Keyternals" + (instance > 1 ? "." + std::to_string(instance) : "") + kind + ".log";
}

// private.cpp holds local-only additions
#ifdef KEYTERNALS_PRIVATE
#include "private.cpp"
#endif

static void install()
{
	InitializeCriticalSection(&log_lock);
	load_config();
#ifdef KEYTERNALS_PRIVATE
	private_startup();
#endif
	if (cfg_console)
	{
		AllocConsole();
		SetConsoleTitleA(instance > 1 ? (BOOTSTRAPPER_TITLE " #" + std::to_string(instance)).c_str() : BOOTSTRAPPER_TITLE);
		FILE* f;
		freopen_s(&f, "CONOUT$", "w", stdout);
	}
	// the last session's log survives one relaunch, so its crash trace is not lost
	MoveFileExA(log_name("").c_str(), log_name(".prev").c_str(), MOVEFILE_REPLACE_EXISTING);
	log_file = _fsopen(log_name("").c_str(), "w", _SH_DENYWR);

	log(BOOTSTRAPPER_TITLE);
	AddVectoredExceptionHandler(1, &trace_crash);
	log("Server: http://%s:%u", cfg_host.c_str(), cfg_port);

	apply_default_args();

	HMODULE exe = GetModuleHandleW(nullptr);
	HOOK("WININET.dll", InternetConnectA);
	HOOK("WININET.dll", InternetConnectW);
	HOOK("WININET.dll", HttpOpenRequestA);
	HOOK("WININET.dll", HttpOpenRequestW);
	HOOK("WINHTTP.dll", WinHttpConnect);
	HOOK("WINHTTP.dll", WinHttpOpenRequest);
	HOOK("WS2_32.dll", getaddrinfo);
	log("  %-20s %s", "connect", patch_iat(exe, "WS2_32.dll", "connect", &hk_connect, &og_connect, 4) ? "hooked" : "NOT FOUND");
	log("  %-20s %s", "gethostbyname", patch_iat(exe, "WS2_32.dll", "gethostbyname", &hk_gethostbyname, &og_gethostbyname, 52) ? "hooked" : "NOT FOUND");
	if (!is_game_image(exe))
	{
		log("  game patches       skipped (this exe is not The Amazing Eternals 2017.08.30.12.59)");
		return;
	}
#ifdef KEYTERNALS_PRIVATE
	private_patches(exe);
#endif
	redirect_web_server(exe);
	patch_config_overrides(exe);
	add_lua_os_library(exe);
	enable_bots(exe);
	block_stats_upload(exe);
	use_plain_irc(exe);
	refresh_profile_cache(exe);
	sync_inventory_with_notifications(exe);
	fit_news_title(exe);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
	if (reason == DLL_PROCESS_ATTACH)
	{
		DisableThreadLibraryCalls(inst);
		install();
	}
	return TRUE;
}