from subprocess import call
from colorama import Fore
import platform

system = platform.uname().system

def main(ast):
    global system
    try:
        call(["nasm", "-h"])
        if system == "Windows":
            call(["cls"])
        else:
            call(["clear"])
    except:
        if system == "Windows":
            print(f"{Fore.RED}Nasm is not installed. {Fore.WHITE}Please visit: {Fore.BLUE}https://www.nasm.us/pub/nasm/releasebuilds/?C=M;O=D{Fore.WHITE} and download an appropriate version.")
        else:
            print(f"{Fore.RED}Nasm is not installed. {Fore.WHITE}Please run: {Fore.BLUE}sudo apt-get install nasm{Fore.WHITE} and download the appropriate version.")
        exit(1)