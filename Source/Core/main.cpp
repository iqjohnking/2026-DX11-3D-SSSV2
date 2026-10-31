#include "Core/Application.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    Application app;
    return app.Run(instance, showCommand);
}
