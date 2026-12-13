#include <iostream>
#include <chrono>
#include <ctime>
#include <cstring>
#include <string>
#include <thread>
#include <windows.h>
#include <fstream>
#include "json.hpp"

#pragma comment(lib, "winmm.lib")

using json = nlohmann::json;
using namespace std;

static string exeDir()
{
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    string dir(path);
    size_t pos = dir.find_last_of("\\/");
    return pos == string::npos ? "." : dir.substr(0, pos);
}

static bool mci(const string &cmd, char *out = nullptr, DWORD outLen = 0)
{
    MCIERROR err = mciSendStringA(cmd.c_str(), out, outLen, nullptr);
    if (err != 0)
    {
        char msg[256] = {0};
        mciGetErrorStringA(err, msg, sizeof(msg));
        cerr << "MCI-fout (" << err << "): " << msg << endl;
        return false;
    }
    return true;
}

static void playWilhelmus(const string &mp3Path)
{
    if (!mci("open \"" + mp3Path + "\" type MPEGVideo alias mp3"))
        return;
    if (!mci("play mp3"))
    {
        mci("close mp3");
        return;
    }

    char status[128] = {0};
    do
    {
        this_thread::sleep_for(chrono::milliseconds(100));
        if (!mci("status mp3 mode", status, sizeof(status)))
            break;
    } while (strcmp(status, "playing") == 0);

    mci("close mp3");
}

int main()
{
    const string dir = exeDir();
    const string settingsPath = dir + "\\settings.json";
    const string mp3Path = dir + "\\wilhelmus.mp3";

    ifstream f(settingsPath);
    if (!f.is_open())
    {
        cerr << "settings.json niet gevonden (" << settingsPath << ")" << endl;
        return 1;
    }

    cout << "Instellingen lezen.." << endl;

    json data;
    try
    {
        data = json::parse(f);
    }
    catch (const json::exception &e)
    {
        cerr << "settings.json is geen geldige JSON: " << e.what() << endl;
        return 1;
    }

    if (!data.is_object() || !data.contains("alarm") || !data["alarm"].is_object())
    {
        cerr << "settings.json mist een \"alarm\" object." << endl;
        return 1;
    }

    const json &alarm = data["alarm"];
    if (alarm.contains("enabled") && !alarm["enabled"].is_boolean())
    {
        cerr << "\"enabled\" moet true of false zijn." << endl;
        return 1;
    }
    if (!alarm.value("enabled", true))
    {
        cout << "Wekker staat uit (\"enabled\": false)." << endl;
        return 0;
    }

    auto readInt = [&alarm](const char *name, int &out) -> bool
    {
        if (!alarm.contains(name) || !alarm[name].is_number_integer())
        {
            cerr << "\"alarm\"." << name << " ontbreekt of is geen geheel getal." << endl;
            return false;
        }
        out = alarm[name].get<int>();
        return true;
    };

    int hour, minute, second;
    if (!readInt("hour", hour) || !readInt("minute", minute) || !readInt("second", second))
        return 1;

    if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59)
    {
        cerr << "Ongeldige wektijd in settings.json: " << hour << ":" << minute << ":" << second << endl;
        return 1;
    }

    if (GetFileAttributesA(mp3Path.c_str()) == INVALID_FILE_ATTRIBUTES)
        cerr << "Let op: wilhelmus.mp3 niet gevonden naast de exe (" << mp3Path << ")" << endl;

    cout << "Wekker ingesteld op: " << hour << ":" << minute << ":" << second << endl;

    while (true)
    {
        // Next occurrence of the alarm, strictly in the future
        time_t nowT = chrono::system_clock::to_time_t(chrono::system_clock::now());
        tm target{};
        localtime_s(&target, &nowT);
        target.tm_hour = hour;
        target.tm_min = minute;
        target.tm_sec = second;
        target.tm_isdst = -1;
        time_t targetT = mktime(&target);
        if (targetT <= nowT)
        {
            target.tm_mday += 1;
            target.tm_isdst = -1;
            targetT = mktime(&target);
        }

        tm shown{};
        localtime_s(&shown, &targetT);
        cout << "Volgende alarm: " << shown.tm_mday << "-" << (shown.tm_mon + 1)
             << " " << shown.tm_hour << ":" << shown.tm_min << ":" << shown.tm_sec << endl;

        while (chrono::system_clock::to_time_t(chrono::system_clock::now()) < targetT)
            this_thread::sleep_for(chrono::milliseconds(250));

        cout << "Alarm actief." << endl;
        playWilhelmus(mp3Path);
    }

    return 0;
}
