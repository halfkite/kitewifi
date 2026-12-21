package com.halfkite.kwifi;

interface IShellService {
    // Shizuku UserService reserves transaction 16777115 (AIDL offset 16777114).
    void destroy() = 16777114;
    String exec(String cmd, int timeoutMs) = 1;
    int getUid() = 2;
}
