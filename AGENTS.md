# Project working rules

- Read README.md first. This project starts with a minimal Win32/DX11 application.
- Make changes only when the user asks to implement or fix something.
- Keep D:\work\2026-DX11-3D-SSS as the migration reference. Do not edit or delete reference files while working on V2.
- Migrate one requested feature at a time. Keep tuned values and asset/data behavior unless the user requests changes.
- Game explicitly schedules updates. Shared managers use std::shared_ptr<T> GetInstance() and return the same instance.
- Keep the flow main -> Application -> Game. Main only enters the program; Application owns Windows interactions and the main loop; Game owns game-content scheduling.
- Add a class or abstraction only when an implemented feature needs it. Keep initialization and shutdown explicit.
- Name every shared base class with the Base suffix and make it abstract. Instantiate concrete derived classes only.
- Encode C++ .h/.cpp as UTF-8 with BOM and CRLF. Shaders use UTF-8 without BOM.
- Confirm Visual Studio 2026 is installed before running its tools. Build the actual .vcxproj with one appropriate check; do not launch the game for runtime/UI confirmation unless asked.
- When a filesystem sandbox is enabled, MSBuild needs sandbox-exempt execution because it enumerates Microsoft SDKs under LocalAppData. This does not authorize UAC or Administrator execution.
- Keep checks minimal for this private single-person project. Do not commit, push, or delete user files without a request.
