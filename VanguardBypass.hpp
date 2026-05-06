#pragma once

#include <windows.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#include <psapi.h>
#include <algorithm>
#include <sstream>
#include <winsvc.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "psapi.lib")

class VanguardAtlatma {
private:
    std::vector<DWORD> askiyaAlinanThreadler;
    std::vector<DWORD> dnsCacheThreadler;
    HANDLE hDnsCacheProcess;
    DWORD vgcPID;
    bool bypassAktif;
    bool monitoringAktif;
    bool dnsFreezeYapildi;
    std::wstring statusMesaji;
    HANDLE hBypassThread;
    HANDLE hMonitoringThread;
    HANDLE hDnsSecondFreezeThread;
    
    // CPU monitoring icin
    struct ProcessCpuInfo {
        DWORD pid;
        ULONGLONG lastKernelTime;
        ULONGLONG lastUserTime;
    };
    ProcessCpuInfo vgcCpuInfo;

    // Debug yetkileri al
    bool HataAyiklamaHaklariniEtkinlestir() {
        HANDLE hToken;
        TOKEN_PRIVILEGES tp;
        LUID luid;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken))
            return false;
        if (!LookupPrivilegeValue(NULL, SE_DEBUG_NAME, &luid)) {
            CloseHandle(hToken);
            return false;
        }
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(TOKEN_PRIVILEGES), NULL, NULL);
        CloseHandle(hToken);
        return true;
    }

    // Process bul
    DWORD ProsesBul(const std::wstring& prosesIsmi) {
        HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnapshot == INVALID_HANDLE_VALUE) return 0;
        
        PROCESSENTRY32W pe;
        pe.dwSize = sizeof(pe);
        if (!Process32FirstW(hSnapshot, &pe)) {
            CloseHandle(hSnapshot);
            return 0;
        }
        do {
            std::wstring mevcutProses(pe.szExeFile);
            std::transform(mevcutProses.begin(), mevcutProses.end(), mevcutProses.begin(), ::towlower);
            std::wstring hedefProses(prosesIsmi);
            std::transform(hedefProses.begin(), hedefProses.end(), hedefProses.begin(), ::towlower);
            
            if (mevcutProses == hedefProses) {
                CloseHandle(hSnapshot);
                return pe.th32ProcessID;
            }
        } while (Process32NextW(hSnapshot, &pe));
        CloseHandle(hSnapshot);
        return 0;
    }

    // Valorant'i kapat (Riot Client kapatilmaz)
    void ValorantKapat() {
        DWORD valorantPID = ProsesBul(L"VALORANT-Win64-Shipping.exe");
        if (valorantPID != 0) {
            HANDLE hValorant = OpenProcess(PROCESS_TERMINATE, FALSE, valorantPID);
            if (hValorant) {
                TerminateProcess(hValorant, 0);
                CloseHandle(hValorant);
            }
        }
    }

    // Process'i isimle kapat
    void KillProcessByName(const wchar_t* processName) {
        HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnapshot == INVALID_HANDLE_VALUE) return;
        
        PROCESSENTRY32W pe;
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(hSnapshot, &pe)) {
            do {
                std::wstring currentProcess(pe.szExeFile);
                std::transform(currentProcess.begin(), currentProcess.end(), currentProcess.begin(), ::towlower);
                std::wstring targetProcess(processName);
                std::transform(targetProcess.begin(), targetProcess.end(), targetProcess.begin(), ::towlower);
                
                if (currentProcess == targetProcess) {
                    HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                    if (hProcess) {
                        TerminateProcess(hProcess, 0);
                        CloseHandle(hProcess);
                    }
                }
            } while (Process32NextW(hSnapshot, &pe));
        }
        CloseHandle(hSnapshot);
    }

    // Firewall kurallari
    void GuvenlikDuvariKuraliEkle(const std::wstring& kuralIsmi, const std::wstring& programYolu, bool giden) {
        std::wstringstream ss;
        ss << L"netsh advfirewall firewall add rule name=\"" << kuralIsmi 
           << L"\" dir=" << (giden ? L"out" : L"in") 
           << L" action=block program=\"" << programYolu 
           << L"\" enable=yes profile=any > nul 2>&1";
        _wsystem(ss.str().c_str());
    }

    void GuvenlikDuvariKuraliSil(const std::wstring& kuralIsmi) {
        std::wstringstream ss;
        ss << L"netsh advfirewall firewall delete rule name=\"" << kuralIsmi << L"\" > nul 2>&1";
        _wsystem(ss.str().c_str());
    }

    void GuvenlikDuvariEngellemeleri() {
        std::wstring vgcYolu = L"C:\\Program Files\\Riot Vanguard\\vgc.exe";
        std::wstring vgmYolu = L"C:\\Program Files\\Riot Vanguard\\vgm.exe";
        GuvenlikDuvariKuraliEkle(L"Block vgc.exe Outbound", vgcYolu, true);
        GuvenlikDuvariKuraliEkle(L"Block vgc.exe Inbound", vgcYolu, false);
        GuvenlikDuvariKuraliEkle(L"Block vgm.exe Outbound", vgmYolu, true);
    }

    void GuvenlikDuvariKurallariniTemizle() {
        GuvenlikDuvariKuraliSil(L"Block vgc.exe Outbound");
        GuvenlikDuvariKuraliSil(L"Block vgc.exe Inbound");
        GuvenlikDuvariKuraliSil(L"Block vgm.exe Outbound");
    }

    // VGC servisini baslat
    void VgcServisiniBaslat() {
        _wsystem(L"net start vgc > nul 2>&1");
        _wsystem(L"net start vgk > nul 2>&1");
    }

    // Service PID al
    DWORD GetServicePID(const wchar_t* serviceName) {
        SC_HANDLE hSCManager = OpenSCManagerW(NULL, NULL, SC_MANAGER_ENUMERATE_SERVICE);
        if (!hSCManager) return 0;
        
        SC_HANDLE hService = OpenServiceW(hSCManager, serviceName, SERVICE_QUERY_STATUS);
        if (!hService) {
            CloseServiceHandle(hSCManager);
            return 0;
        }
        
        SERVICE_STATUS_PROCESS ssp;
        DWORD dwBytesNeeded;
        if (!QueryServiceStatusEx(hService, SC_STATUS_PROCESS_INFO, (LPBYTE)&ssp, sizeof(SERVICE_STATUS_PROCESS), &dwBytesNeeded)) {
            CloseServiceHandle(hService);
            CloseServiceHandle(hSCManager);
            return 0;
        }
        
        DWORD pid = ssp.dwProcessId;
        CloseServiceHandle(hService);
        CloseServiceHandle(hSCManager);
        return pid;
    }
    
    // DNS Cache dondur
    bool DnsCacheFreeze() {
        _wsystem(L"sc stop Dnscache >nul 2>&1");
        Sleep(300);
        _wsystem(L"sc start Dnscache >nul 2>&1");
        Sleep(500);
        
        DWORD dnsPid = GetServicePID(L"Dnscache");
        if (dnsPid == 0) return false;
        
        hDnsCacheProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, dnsPid);
        if (!hDnsCacheProcess) return false;
        
        HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (hSnapshot == INVALID_HANDLE_VALUE) return false;
        
        THREADENTRY32 te;
        te.dwSize = sizeof(THREADENTRY32);
        dnsCacheThreadler.clear();
        
        if (Thread32First(hSnapshot, &te)) {
            do {
                if (te.th32OwnerProcessID == dnsPid) {
                    HANDLE hThread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
                    if (hThread) {
                        SuspendThread(hThread);
                        dnsCacheThreadler.push_back(te.th32ThreadID);
                        CloseHandle(hThread);
                    }
                }
            } while (Thread32Next(hSnapshot, &te));
        }
        CloseHandle(hSnapshot);
        
        dnsFreezeYapildi = !dnsCacheThreadler.empty();
        return dnsFreezeYapildi;
    }
    
    // DNS Cache coz
    void DnsCacheUnfreeze() {
        for (DWORD threadID : dnsCacheThreadler) {
            HANDLE hThread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, threadID);
            if (hThread) {
                ResumeThread(hThread);
                CloseHandle(hThread);
            }
        }
        dnsCacheThreadler.clear();
        
        if (hDnsCacheProcess) {
            CloseHandle(hDnsCacheProcess);
            hDnsCacheProcess = NULL;
        }
        dnsFreezeYapildi = false;
    }

    // VGC CPU kullanimi kontrol
    double GetVgcCpuUsage() {
        if (vgcPID == 0) return 0.0;
        
        HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, vgcPID);
        if (!hProcess) return 0.0;
        
        FILETIME ftCreation, ftExit, ftKernel, ftUser;
        if (!GetProcessTimes(hProcess, &ftCreation, &ftExit, &ftKernel, &ftUser)) {
            CloseHandle(hProcess);
            return 0.0;
        }
        
        ULARGE_INTEGER kernel, user;
        kernel.LowPart = ftKernel.dwLowDateTime;
        kernel.HighPart = ftKernel.dwHighDateTime;
        user.LowPart = ftUser.dwLowDateTime;
        user.HighPart = ftUser.dwHighDateTime;
        
        ULONGLONG currentTime = kernel.QuadPart + user.QuadPart;
        double cpuUsage = 0.0;
        
        if (vgcCpuInfo.lastKernelTime != 0) {
            ULONGLONG timeDiff = currentTime - (vgcCpuInfo.lastKernelTime + vgcCpuInfo.lastUserTime);
            if (timeDiff > 0) {
                cpuUsage = (double)timeDiff / 100000.0;
            }
        }
        
        vgcCpuInfo.lastKernelTime = kernel.QuadPart;
        vgcCpuInfo.lastUserTime = user.QuadPart;
        
        CloseHandle(hProcess);
        return cpuUsage;
    }

    // VGC threadlerini askiya al
    void VgcThreadleriniAskiyaAl() {
        if (vgcPID == 0) {
            vgcPID = ProsesBul(L"vgc.exe");
            if (vgcPID == 0) return;
        }
        
        HANDLE hVgc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, vgcPID);
        if (!hVgc) {
            vgcPID = ProsesBul(L"vgc.exe");
            if (vgcPID == 0) return;
            hVgc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, vgcPID);
            if (!hVgc) return;
        }
        
        SetPriorityClass(hVgc, IDLE_PRIORITY_CLASS);
        
        HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (hSnapshot != INVALID_HANDLE_VALUE) {
            THREADENTRY32 te;
            te.dwSize = sizeof(THREADENTRY32);
            
            if (Thread32First(hSnapshot, &te)) {
                do {
                    if (te.th32OwnerProcessID == vgcPID) {
                        bool zatenVar = false;
                        for (DWORD tid : askiyaAlinanThreadler) {
                            if (tid == te.th32ThreadID) {
                                zatenVar = true;
                                break;
                            }
                        }
                        if (!zatenVar) {
                            HANDLE hThread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
                            if (hThread) {
                                SuspendThread(hThread);
                                askiyaAlinanThreadler.push_back(te.th32ThreadID);
                                CloseHandle(hThread);
                            }
                        }
                    }
                } while (Thread32Next(hSnapshot, &te));
            }
            CloseHandle(hSnapshot);
        }
        CloseHandle(hVgc);
    }

    // VGC threadlerini devam ettir
    void VgcThreadleriniDevamEttir() {
        for (DWORD threadID : askiyaAlinanThreadler) {
            HANDLE hThread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, threadID);
            if (hThread) {
                ResumeThread(hThread);
                CloseHandle(hThread);
            }
        }
        askiyaAlinanThreadler.clear();
        
        if (vgcPID != 0) {
            HANDLE hVgc = OpenProcess(PROCESS_SET_INFORMATION, FALSE, vgcPID);
            if (hVgc) {
                SetPriorityClass(hVgc, NORMAL_PRIORITY_CLASS);
                CloseHandle(hVgc);
            }
        }
    }

    // Bypass thread
    static DWORD WINAPI BypassThread(LPVOID lpParam) {
        VanguardAtlatma* self = (VanguardAtlatma*)lpParam;
        self->AnaBypassRutini();
        return 0;
    }
    
    // Safe exit thread
    static DWORD WINAPI SafeExitThread(LPVOID lpParam) {
        VanguardAtlatma* self = (VanguardAtlatma*)lpParam;
        self->SafeExitIslemleri();
        return 0;
    }

    // Monitoring thread
    static DWORD WINAPI MonitoringThread(LPVOID lpParam) {
        VanguardAtlatma* self = (VanguardAtlatma*)lpParam;
        
        while (self->monitoringAktif) {
            DWORD currentVgcPID = self->ProsesBul(L"vgc.exe");
            if (currentVgcPID != 0) {
                if (currentVgcPID != self->vgcPID) {
                    self->vgcPID = currentVgcPID;
                }
                // VGC threadlerini askiya al
                self->VgcThreadleriniAskiyaAl();
                
                // Priority'yi surekli dusuk tut
                HANDLE hVgc = OpenProcess(PROCESS_SET_INFORMATION, FALSE, self->vgcPID);
                if (hVgc) {
                    SetPriorityClass(hVgc, IDLE_PRIORITY_CLASS);
                    CloseHandle(hVgc);
                }
            }
            Sleep(2000);
        }
        return 0;
    }
    
    // DNS ikinci freeze thread - 1 dk bekle, freeze et ve KALICI (unfreeze yok)
    static DWORD WINAPI DnsSecondFreezeThread(LPVOID lpParam) {
        VanguardAtlatma* self = (VanguardAtlatma*)lpParam;
        
        // 1 dakika bekle - geri sayım ile
        for (int i = 60; i > 0 && self->monitoringAktif; i--) {
            wchar_t msg[100];
            swprintf_s(msg, 100, L"INJECT THE CHEAT in %ds ... ", i);
            self->StatusGuncelle(msg);
            Sleep(1000);
        }
        
        if (!self->monitoringAktif) return 0;
        
        // DNS'i freeze et (2. ve son kez - KALICI)
        self->StatusGuncelle(L"initializing ... ");
        if (self->DnsCacheFreeze()) {
            self->StatusGuncelle(L" Bypass active! enjoy...");
        }
        
        // Unfreeze YOK - kalici freeze
        return 0;
    }

    // Ana bypass rutini
    void AnaBypassRutini() {
        // 1. Eger Valorant aciksa, kapat ve safe exit yap
        if (ProsesBul(L"VALORANT-Win64-Shipping.exe") != 0) {
            StatusGuncelle(L"Valorant is running! Closing and resetting...");
            
            // Valorant'i kapat
            ValorantKapat();
            Sleep(2000);
            
            // Safe exit islemlerini yap (senkron)
            monitoringAktif = false;
            Sleep(500);
            DnsCacheUnfreeze();
            _wsystem(L"sc stop Dnscache >nul 2>&1");
            Sleep(500);
            _wsystem(L"sc start Dnscache >nul 2>&1");
            Sleep(500);
            VgcThreadleriniDevamEttir();
            GuvenlikDuvariKurallariniTemizle();
            VgcServisiniBaslat();
            Sleep(2000);
            
            // Durumlari sifirla
            dnsFreezeYapildi = false;
            vgcPID = 0;
            askiyaAlinanThreadler.clear();
            dnsCacheThreadler.clear();
            
            StatusGuncelle(L"Reset complete. Waiting for Valorant...");
        }
        
        // 2. Valorant'in acilmasini bekle
        StatusGuncelle(L"Waiting for Valorant...");
        while (ProsesBul(L"VALORANT-Win64-Shipping.exe") == 0) {
            if (!bypassAktif) return;
            Sleep(500);
        }
        StatusGuncelle(L"Game detected!");
        
        // 3. Oyun acildiktan 8 saniye bekle
        StatusGuncelle(L"processing pls wait ...");
        for (int i = 0; i < 80 && bypassAktif; i++) {
            Sleep(100);
        }
        if (!bypassAktif) return;
        
        // 4. VGC'yi bul
        vgcPID = ProsesBul(L"vgc.exe");
        if (vgcPID == 0) {
            StatusGuncelle(L"processing pls wait ...");
            for (int i = 0; i < 10 && vgcPID == 0 && bypassAktif; i++) {
                Sleep(1000);
                vgcPID = ProsesBul(L"vgc.exe");
            }
        }
        if (!bypassAktif) return;
        
        // 5. VGC CPU kontrolu - %0.1 veya ustu olunca DNS freeze (HEMEN)
        StatusGuncelle(L"processing pls wait ...");
        vgcCpuInfo.lastKernelTime = 0;
        vgcCpuInfo.lastUserTime = 0;
        
        bool cpuSpikeDetected = false;
        for (int i = 0; i < 500 && !cpuSpikeDetected && bypassAktif; i++) {
            double cpu = GetVgcCpuUsage();
            if (cpu >= 0.1) {
                cpuSpikeDetected = true;
                StatusGuncelle(L"processing pls wait ...");
                break;
            }
            Sleep(50); // Daha sık kontrol
        }
        if (!bypassAktif) return;
        
        // 6. DNS Cache'i dondur (HEMEN - bekleme yok)
        StatusGuncelle(L"processing pls wait ...");
        if (DnsCacheFreeze()) {
            // Mesaj gösterme
        } else {
            StatusGuncelle(L"processing pls wait ...");
        }
        if (!bypassAktif) return;
        
        // 7. Firewall kurallari ekle
        StatusGuncelle(L"processing pls wait ...");
        GuvenlikDuvariEngellemeleri();
        if (!bypassAktif) return;
        
        // 8. VGC threadlerini askiya al
        StatusGuncelle(L"processing pls wait ...");
        VgcThreadleriniAskiyaAl();
        for (int i = 0; i < 5 && bypassAktif; i++) {
            Sleep(100);
        }
        if (!bypassAktif) {
            DnsCacheUnfreeze();
            VgcThreadleriniDevamEttir();
            GuvenlikDuvariKurallariniTemizle();
            return;
        }
        VgcThreadleriniAskiyaAl();
        
        // 9. DNS freeze 25 saniye
        StatusGuncelle(L"Success ! wait ... ");
        for (int i = 0; i < 250 && bypassAktif; i++) {
            Sleep(100);
        }
        if (!bypassAktif) {
            DnsCacheUnfreeze();
            VgcThreadleriniDevamEttir();
            GuvenlikDuvariKurallariniTemizle();
            return;
        }
        
        // 10. DNS Cache'i coz
        DnsCacheUnfreeze();
        StatusGuncelle(L"wait ... ");
        if (!bypassAktif) {
            VgcThreadleriniDevamEttir();
            GuvenlikDuvariKurallariniTemizle();
            return;
        }
        
        // 11. VGC threadlerini tekrar askiya al
        VgcThreadleriniAskiyaAl();
        for (int i = 0; i < 3 && bypassAktif; i++) {
            Sleep(100);
        }
        if (!bypassAktif) {
            VgcThreadleriniDevamEttir();
            GuvenlikDuvariKurallariniTemizle();
            return;
        }
        VgcThreadleriniAskiyaAl();
        
        // 12. Monitoring ve 2. DNS freeze baslat
        if (!bypassAktif) return;
        monitoringAktif = true;
        hMonitoringThread = CreateThread(NULL, 0, MonitoringThread, this, 0, NULL);
        hDnsSecondFreezeThread = CreateThread(NULL, 0, DnsSecondFreezeThread, this, 0, NULL);
        
        StatusGuncelle(L"start match ... ");
    }

    // Safe exit islemleri - VALORANT'I DA KAPATIR
    void SafeExitIslemleri() {
        StatusGuncelle(L"Stopping all processes...");
        
        // BYPASS'I TAMAMEN DURDUR
        bypassAktif = false;
        monitoringAktif = false;
        
        // Thread'leri bekle ve kapat
        if (hBypassThread) {
            WaitForSingleObject(hBypassThread, 2000);
            CloseHandle(hBypassThread);
            hBypassThread = NULL;
        }
        if (hMonitoringThread) {
            WaitForSingleObject(hMonitoringThread, 1000);
            CloseHandle(hMonitoringThread);
            hMonitoringThread = NULL;
        }
        if (hDnsSecondFreezeThread) {
            WaitForSingleObject(hDnsSecondFreezeThread, 1000);
            CloseHandle(hDnsSecondFreezeThread);
            hDnsSecondFreezeThread = NULL;
        }
        Sleep(500);
        
        // DNS unfreeze
        StatusGuncelle(L"Unfreezing DNS Cache...");
        DnsCacheUnfreeze();
        
        // DNS servisini yeniden baslat
        StatusGuncelle(L"Restarting DNS service...");
        _wsystem(L"sc stop Dnscache >nul 2>&1");
        Sleep(1000);
        _wsystem(L"sc start Dnscache >nul 2>&1");
        Sleep(1000);
        
        // VGC threadlerini devam ettir
        StatusGuncelle(L"Resuming VGC threads...");
        VgcThreadleriniDevamEttir();
        
        // Firewall kurallarini temizle
        StatusGuncelle(L"Removing firewall rules...");
        GuvenlikDuvariKurallariniTemizle();
        
        // VALORANT'I KAPAT
        StatusGuncelle(L"Closing Valorant...");
        ValorantKapat();
        Sleep(2000);
        
        // VGC servisini durdur ve yeniden baslat (VAN 68 hatasini onlemek icin)
        StatusGuncelle(L"Restarting VGC service...");
        _wsystem(L"sc stop vgc >nul 2>&1");
        KillProcessByName(L"vgc.exe");
        Sleep(500);
        _wsystem(L"sc start vgc >nul 2>&1");
        Sleep(500);
        
        // Tum durumlari sifirla
        dnsFreezeYapildi = false;
        vgcPID = 0;
        askiyaAlinanThreadler.clear();
        dnsCacheThreadler.clear();
        
        StatusGuncelle(L"Safe exit completed!");
    }

public:
    VanguardAtlatma() : hDnsCacheProcess(NULL), vgcPID(0), 
                       bypassAktif(false), monitoringAktif(false), 
                       dnsFreezeYapildi(false), statusMesaji(L"Ready"),
                       hBypassThread(NULL), hMonitoringThread(NULL), hDnsSecondFreezeThread(NULL) {
        vgcCpuInfo.pid = 0;
        vgcCpuInfo.lastKernelTime = 0;
        vgcCpuInfo.lastUserTime = 0;
    }
    
    ~VanguardAtlatma() {
        bypassAktif = false;
        monitoringAktif = false;
        
        if (hBypassThread) {
            WaitForSingleObject(hBypassThread, 1000);
            CloseHandle(hBypassThread);
        }
        if (hMonitoringThread) {
            WaitForSingleObject(hMonitoringThread, 1000);
            CloseHandle(hMonitoringThread);
        }
        if (hDnsSecondFreezeThread) {
            WaitForSingleObject(hDnsSecondFreezeThread, 1000);
            CloseHandle(hDnsSecondFreezeThread);
        }
        if (hDnsCacheProcess) {
            CloseHandle(hDnsCacheProcess);
        }
    }

    std::wstring GetStatus() const {
        return statusMesaji;
    }

    void StatusGuncelle(const wchar_t* mesaj) {
        statusMesaji = mesaj;
    }

    void BypassBaslat() {
        if (bypassAktif) {
            StatusGuncelle(L"Bypass already active!");
            return;
        }
        
        HataAyiklamaHaklariniEtkinlestir();
        bypassAktif = true;
        StatusGuncelle(L"Starting bypass...");
        hBypassThread = CreateThread(NULL, 0, BypassThread, this, 0, NULL);
    }

    // BYPASS CALISMASA BILE SAFE EXIT CALISIR
    void SafeExit() {
        StatusGuncelle(L"Starting safe exit...");
        CreateThread(NULL, 0, SafeExitThread, this, 0, NULL);
    }

    bool IsBypassActive() const {
        return bypassAktif;
    }
};






