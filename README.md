## Build

You will need [LLVM](https://github.com/llvm/llvm-project/releases) (`clang++` on PATH) and the Visual Studio Build Tools (MSVC libraries and Windows SDK).

Run `build.bat`. It builds `version.dll` in the same folder.

## Configuration

`Keyternals.ini (next to the game's exe)`:
| Section | Key | Default | Meaning |
| --- | --- | --- | --- |
| Server | Host | 127.0.0.1 | Server address |
| Server | Port | 8780 | Server HTTP port |
| Server | RedirectAllWinINet | 1 | Send every WinINet request to the server |
| Server | RedirectHosts | amazingeternals.com,digitalextremes.com,amazonaws.com,localhost | Hosts to redirect for WinHTTP and DNS |
| Game | Cluster | public | `-cluster:` argument |
| Game | Language | en | `-language:` argument |
| Game | Graphics | auto | auto, dx9, dx10 or dx11 |
| Game | ExtraArgs | | Extra command line arguments |
| Game | SkipNetworkTest | 1 | Skip the network test |
| Game | DeveloperMode | 1 | Developer mode (Force Start) |
| Game | EnableBots | 1 | Fill matches with bots |
| Debug | Console | 1 | Show a console window with the log |

`http://Host:Port/` must be 31 characters or fewer.