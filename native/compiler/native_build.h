#pragma once
// Native application driver. No shell, Python, implicit PATH search or overwrite.
#include "rune_llvm.h"
#include <filesystem>
#include <fstream>
#include <random>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace skell {
namespace fs=std::filesystem;
inline std::string application_ir(const Module& m,bool optimize){
    const auto i=m.find("main");
    if(i==m.functions.size()||std::find(m.exports.begin(),m.exports.end(),i)==m.exports.end()||
       !m.functions[i].inputs.empty()||m.functions[i].result!=Kind::number)
        throw std::runtime_error("application needs revealed main with no inputs yielding number");
    // main's result is a portable process status: integer 0..255. Reject
    // fractions or invalid ranges before converting to integer.
    return emit_llvm(m,optimize)+R"IR(define i32 @main() {
entry:
  %status = call double @sk_main()
  %lo = fcmp oge double %status, 0.0
  %hi = fcmp ole double %status, 2.550000e+02
  %ok = and i1 %lo, %hi
  br i1 %ok, label %convert, label %bad
convert:
  %n = fptosi double %status to i32
  %back = sitofp i32 %n to double
  %exact = fcmp oeq double %back, %status
  br i1 %exact, label %good, label %bad
good:
  ret i32 %n
bad:
  call void @llvm.trap()
  unreachable
}
)IR";
}
struct BuildDirectory {
    fs::path path;
    explicit BuildDirectory(const fs::path& parent){
#ifdef _WIN32
        std::random_device rng;
        for(int i=0;i<32;++i){
            auto p=parent/(".skell-build-"+std::to_string(rng())+"-"+std::to_string(rng()));
            if(fs::create_directory(p)){path=std::move(p);return;}
        }
        throw std::runtime_error("cannot create isolated build directory");
#else
        auto pattern=(parent/".skell-build-XXXXXX").string();
        std::vector<char> name(pattern.begin(),pattern.end());name.push_back('\0');
        const char* p=::mkdtemp(name.data());
        if(!p)throw std::runtime_error("cannot create isolated build directory");
        path=p;
#endif
    }
    BuildDirectory(const BuildDirectory&)=delete;
    BuildDirectory& operator=(const BuildDirectory&)=delete;
    ~BuildDirectory(){std::error_code ec;fs::remove_all(path,ec);}
};
#ifdef _WIN32
inline std::wstring quote_windows(const std::wstring& s){
    std::wstring result=L"\"";std::size_t slashes=0;
    for(wchar_t c:s){
        if(c==L'\\'){++slashes;continue;}
        if(c==L'"')result.append(slashes*2+1,L'\\');
        else result.append(slashes,L'\\');
        slashes=0;result.push_back(c);
    }
    result.append(slashes*2,L'\\');result.push_back(L'"');return result;
}
inline void invoke_clang(const fs::path& driver,const fs::path& ir,const fs::path& executable,bool optimize){
    std::wstring cmd=quote_windows(driver.wstring())+(optimize?L" -O3":L" -O0")+
        L" -ffp-contract=off "+quote_windows(ir.wstring())+L" -o "+quote_windows(executable.wstring());
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION info{};
    if(!CreateProcessW(driver.c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&info))
        throw std::runtime_error("cannot launch selected Clang executable");
    CloseHandle(info.hThread);
    const auto waited=WaitForSingleObject(info.hProcess,INFINITE);
    DWORD exit_code=1;
    const bool ok=waited==WAIT_OBJECT_0&&GetExitCodeProcess(info.hProcess,&exit_code)&&exit_code==0;
    CloseHandle(info.hProcess);
    if(!ok)throw std::runtime_error("Clang build failed");
}
#else
inline void invoke_clang(const fs::path& driver,const fs::path& ir,const fs::path& executable,bool optimize){
    const auto tool=driver.string(),input=ir.string(),output=executable.string();
    const char* args[]={tool.c_str(),optimize?"-O3":"-O0","-ffp-contract=off",input.c_str(),"-o",output.c_str(),"-lm",nullptr};
    const auto pid=fork();
    if(pid<0)throw std::runtime_error("cannot launch selected Clang executable");
    if(pid==0){execv(tool.c_str(),const_cast<char* const*>(args));_exit(127);}
    int status=0;pid_t waited;
    do{waited=waitpid(pid,&status,0);}while(waited<0&&errno==EINTR);
    if(waited!=pid||!WIFEXITED(status)||WEXITSTATUS(status)!=0)throw std::runtime_error("Clang build failed");
}
#endif
inline void build_application(const Module& m,const fs::path& output,const fs::path& driver,bool optimize){
    if(!driver.is_absolute()||!fs::is_regular_file(driver))
        throw std::runtime_error("--clang must name an absolute trusted compiler executable");
#ifdef _WIN32
    const auto is_exe=[](const fs::path& p){
        auto ext=p.extension().wstring();
        for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c-L'A'+L'a');
        return ext==L".exe";
    };
    if(!is_exe(driver)||!is_exe(output))
        throw std::runtime_error("Windows compiler and output must be .exe");
#endif
    const auto dest=fs::absolute(output);
    if(fs::exists(fs::symlink_status(dest)))throw std::runtime_error("output already exists");
    if(!fs::is_directory(dest.parent_path()))throw std::runtime_error("output directory missing");
    if(uses_heap(m)&&sizeof(void*)!=8)throw std::runtime_error("native heap requires a 64-bit target");
    const auto code=application_ir(m,optimize);
    BuildDirectory temp(dest.parent_path());
    const auto ir=temp.path/"app.ll",exe=temp.path/"app.exe";
    {
        std::ofstream stream(ir,std::ios::binary);
        stream.write(code.data(),static_cast<std::streamsize>(code.size()));
        stream.close();
        if(!stream)throw std::runtime_error("cannot write compiler intermediate");
    }
    invoke_clang(driver,ir,exe,optimize);
    if(!fs::is_regular_file(fs::symlink_status(exe))||fs::file_size(exe)==0)
        throw std::runtime_error("compiler did not produce a native executable");
    // Same-filesystem atomic publication. Hard-link fails if destination
    // exists, including symlinks; no destructive rename or overwrite.
    fs::create_hard_link(exe,dest);
}
}
