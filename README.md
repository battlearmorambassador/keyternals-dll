## Build

You will need [LLVM](https://github.com/llvm/llvm-project/releases) (`clang++` on PATH) and the Visual Studio Build Tools (MSVC libraries and Windows SDK).

Run `build.bat`. It builds `version.dll` in the same folder.

## Config

`Keyternals.ini` sits next to the game's exe.

- `[Server]`
  - `Host` and `Port` are where the server is reached, 127.0.0.1 and 8780 by default. `http://Host:Port/` must be 31 characters or fewer.
  - `RedirectAllWinINet` sends every WinINet request to the server.
  - `RedirectHosts` lists the hosts redirected for WinHTTP and DNS.
- `[Game]`
  - `Cluster` and `Language` are passed as `-cluster:` and `-language:`. Note that only English (en) is supported.
  - `Graphics` can be `auto`, `dx9`, `dx10` or `dx11`.
  - `ExtraArgs` is added to the game's command line.
  - `SkipNetworkTest` skips the network test.
  - `DeveloperMode` enables developer mode (Force Start matches).
  - `EnableBots` fills matches with bots.
- `[Debug]`
  - `Console` shows a console window with the log.
