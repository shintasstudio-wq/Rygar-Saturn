/* Portable host launcher. All game construction happens in the bundled guest. */
#ifdef _WIN32
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <wincrypt.h>
#include <direct.h>
#else
#define _GNU_SOURCE
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/prctl.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <errno.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define SOCK SOCKET
#define CLOSE closesocket
#define PAUSE(ms) Sleep(ms)
#else
#define SOCK int
#define CLOSE close
#define PAUSE(ms) usleep((ms)*1000)
#endif
static int reserve_port(void){
 SOCK s=socket(AF_INET,SOCK_STREAM,0);struct sockaddr_in a;memset(&a,0,sizeof(a));a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
 if(bind(s,(struct sockaddr*)&a,sizeof(a))!=0){CLOSE(s);return 0;}
#ifdef _WIN32
 int n=sizeof(a);
#else
 socklen_t n=sizeof(a);
#endif
 getsockname(s,(struct sockaddr*)&a,&n);int port=ntohs(a.sin_port);CLOSE(s);return port;
}
static int healthy(int port){
 SOCK s=socket(AF_INET,SOCK_STREAM,0);struct sockaddr_in a;memset(&a,0,sizeof(a));a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(port);
#ifdef _WIN32
 DWORD limit=500;setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(char*)&limit,sizeof(limit));
#else
 struct timeval limit={.tv_sec=0,.tv_usec=500000};setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof(limit));
#endif
 if(connect(s,(struct sockaddr*)&a,sizeof(a))){CLOSE(s);return 0;}
 const char req[]="GET /health HTTP/1.0\r\nHost: localhost\r\n\r\n";send(s,req,sizeof(req)-1,0);char answer[256];int n=recv(s,answer,sizeof(answer)-1,0);CLOSE(s);if(n<=0)return 0;answer[n]=0;return strstr(answer,"200 OK")!=NULL;
}
static void fail(const char *text){
#ifdef _WIN32
 MessageBoxA(NULL,text,"Rygar Saturn RC1",MB_ICONERROR|MB_OK);
#else
 fprintf(stderr,"Rygar Saturn RC1: %s\n",text);
#endif
}
#ifdef _WIN32
int WINAPI wWinMain(HINSTANCE hi,HINSTANCE hp,PWSTR args,int show){
 (void)hi;(void)hp;(void)args;(void)show;
 WSADATA wsa;if(WSAStartup(MAKEWORD(2,2),&wsa))return 1;
 wchar_t base[32768],tmp[32768],logpath[32768],cmd[65536],qemu[32768];
 GetModuleFileNameW(NULL,base,32768);wchar_t *slash=wcsrchr(base,L'\\');if(!slash)return 1;*slash=0;
 GetTempPathW(32768,tmp);wchar_t session[32768];swprintf(session,32768,L"%lsRygar-Saturn-%lu",tmp,GetCurrentProcessId());CreateDirectoryW(session,NULL);
 swprintf(logpath,32768,L"%ls\\build-appliance.log",session);
 unsigned char random[16];HCRYPTPROV provider;if(!CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_FULL,CRYPT_VERIFYCONTEXT))return 1;
 CryptGenRandom(provider,sizeof(random),random);CryptReleaseContext(provider,0);
 char token[33];for(int i=0;i<16;i++)sprintf(token+i*2,"%02x",random[i]);int port=reserve_port();if(!port){fail("No se puede abrir el servicio local.");return 1;}
 wchar_t wtoken[33];MultiByteToWideChar(CP_UTF8,0,token,-1,wtoken,33);
 swprintf(qemu,32768,L"%ls\\qemu\\qemu-system-x86_64.exe",base);
 /* TCG is always available; no WSL, admin rights or hypervisor installation. */
 swprintf(cmd,65536,L"\"%ls\" -machine pc -accel tcg,thread=multi -cpu max -smp 4 -m 4096 -nodefaults -no-user-config -display none -monitor none -serial \"file:%ls\" -L \"%ls\\qemu\\share\" -kernel \"%ls\\payload\\vmlinuz\" -drive \"file=%ls\\payload\\rootfs.qcow2,if=virtio,format=qcow2,snapshot=on\" -append \"console=ttyS0 root=/dev/vda rootwait rw init=/init quiet panic=-1 rygar.token=%ls\" -netdev \"user,id=n1,restrict=on,hostfwd=tcp:127.0.0.1:%d-:8080\" -device e1000,netdev=n1,romfile= -no-reboot",qemu,logpath,base,base,base,wtoken,port);
 STARTUPINFOW si={.cb=sizeof(si)};PROCESS_INFORMATION pi;
 if(!CreateProcessW(qemu,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,base,&si,&pi)){fail("No se puede iniciar el entorno integrado de Rygar. Reinstala el paquete completo.");return 1;}
 HANDLE job=CreateJobObjectW(NULL,NULL);
 if(job){JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;ZeroMemory(&limits,sizeof(limits));limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof(limits));AssignProcessToJobObject(job,pi.hProcess);}
 int ready=0;for(int i=0;i<720;i++){if(WaitForSingleObject(pi.hProcess,0)==WAIT_OBJECT_0)break;if(healthy(port)){ready=1;break;}PAUSE(250);}
 if(!ready){fail("El entorno integrado no ha arrancado. Se necesitan al menos 8 GB de RAM. Consulta el registro en la carpeta temporal Rygar-Saturn.");TerminateProcess(pi.hProcess,1);return 1;}
 wchar_t url[256];swprintf(url,256,L"http://127.0.0.1:%d/?token=%ls",port,wtoken);ShellExecuteW(NULL,L"open",url,NULL,NULL,SW_SHOWNORMAL);
 WaitForSingleObject(pi.hProcess,INFINITE);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);if(job)CloseHandle(job);WSACleanup();return 0;
}
#else
int main(int argc,char **argv){
 (void)argc;(void)argv;signal(SIGPIPE,SIG_IGN);
 char exe[4096],base[4096],session[]="/tmp/rygar-desktop-XXXXXX",qemu[4096],loader[4096],libs[8192],firmware[4096],kernel[4096],initrd[4096],log[4096],net[256],append[256],url[256];
 ssize_t n=readlink("/proc/self/exe",exe,sizeof(exe)-1);if(n<0)return 1;exe[n]=0;strcpy(base,exe);char *s=strrchr(base,'/');if(!s)return 1;*s=0;
 if(!mkdtemp(session))return 1;
 snprintf(qemu,sizeof(qemu),"%s/host/usr/bin/qemu-system-x86_64",base);snprintf(loader,sizeof(loader),"%s/host/lib64/ld-linux-x86-64.so.2",base);
 snprintf(libs,sizeof(libs),"%s/host/usr/lib/x86_64-linux-gnu:%s/host/usr/lib",base,base);
 snprintf(firmware,sizeof(firmware),"%s/firmware",base);snprintf(kernel,sizeof(kernel),"%s/payload/vmlinuz",base);snprintf(initrd,sizeof(initrd),"file=%s/payload/rootfs.qcow2,if=virtio,format=qcow2,snapshot=on",base);snprintf(log,sizeof(log),"file:%s/build-appliance.log",session);
 unsigned char random[16];int fd=open("/dev/urandom",O_RDONLY);if(fd<0||read(fd,random,sizeof(random))!=sizeof(random))return 1;close(fd);
 char token[33];for(int i=0;i<16;i++)sprintf(token+i*2,"%02x",random[i]);int port=reserve_port();if(!port)return 1;
 snprintf(net,sizeof(net),"user,id=n1,restrict=on,hostfwd=tcp:127.0.0.1:%d-:8080",port);snprintf(append,sizeof(append),"console=ttyS0 root=/dev/vda rootwait rw init=/init quiet panic=-1 rygar.token=%s",token);
 pid_t child=fork();if(!child){
  prctl(PR_SET_PDEATHSIG,SIGTERM);
  char err[4096];snprintf(err,sizeof(err),"%s/qemu.log",session);int f=open(err,O_WRONLY|O_CREAT|O_TRUNC,0600);dup2(f,1);dup2(f,2);close(f);
  char modules[4096];snprintf(modules,sizeof(modules),"%s/host/usr/lib/x86_64-linux-gnu/qemu",base);setenv("QEMU_MODULE_DIR",modules,1);
  const char *machine=access("/dev/kvm",R_OK|W_OK)==0?"pc,accel=kvm:tcg":"pc,accel=tcg";
  execl(loader,loader,"--library-path",libs,qemu,"-machine",machine,"-cpu","max","-smp","4","-m","4096","-nodefaults","-no-user-config","-display","none","-monitor","none","-serial",log,"-L",firmware,"-kernel",kernel,"-drive",initrd,"-append",append,"-netdev",net,"-device","e1000,netdev=n1,romfile=","-no-reboot",(char*)NULL);_exit(127);
 }
 int ready=0,status;for(int i=0;i<720;i++){if(waitpid(child,&status,WNOHANG)==child)break;if(healthy(port)){ready=1;break;}PAUSE(250);}
 if(!ready){fprintf(stderr,"No arranca el entorno integrado. Registro: %s\n",session);kill(child,SIGTERM);waitpid(child,&status,0);return 1;}
 snprintf(url,sizeof(url),"http://127.0.0.1:%d/?token=%s",port,token);
 printf("Rygar Saturn RC1: %s\n",url);fflush(stdout);
 if(!getenv("RYGAR_NO_BROWSER")){pid_t browser=fork();if(!browser){execlp("xdg-open","xdg-open",url,(char*)NULL);_exit(127);}}
 waitpid(child,&status,0);return WIFEXITED(status)?WEXITSTATUS(status):1;
}
#endif
