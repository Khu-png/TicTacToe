#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define BUF_SIZE 4096

ssize_t send_all(int sock, const char *buf, size_t len){
    size_t total=0;
    while(total<len){
        ssize_t n=send(sock,buf+total,len-total,0);
        if(n<=0) return n;
        total+=n;
    }
    return total;
}

void trim_newline(char *s){
    size_t n=strlen(s);
    while(n>0 && (s[n-1]=='\n' || s[n-1]=='\r')){ s[n-1]='\0'; n--; }
}

int main(int argc, char *argv[]){
    if(argc<3){ printf("Usage: %s <server_ip> <port>\n", argv[0]); return 1; }
    char *server_ip = argv[1];
    int port = atoi(argv[2]);

    int sock = socket(AF_INET,SOCK_STREAM,0);
    if(sock<0){ perror("socket"); return 1; }

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = inet_addr(server_ip);

    if(connect(sock,(struct sockaddr*)&addr,sizeof(addr))<0){ perror("connect"); return 1; }

    int choice;
    char username[128], password[128];
    int logged_in=0;

    while(1){
        printf("\n=== MENU ===\n");
        printf("1. LOGIN\n2. REGISTER\n3. LOGOUT\n4. LIST_PLAYERS\n5. EXIT\n");
        
        // Xử lý nhập choice an toàn
        char line[16];
        printf("Choice: ");
        if (!fgets(line, sizeof(line), stdin)) continue; // đọc cả dòng
        trim_newline(line);
        
        choice = atoi(line); // chuyển sang số
        if (choice < 1 || choice > 5) {
            printf("Invalid choice\n");
            continue;
        }

        char buf[BUF_SIZE];

        if(choice==1){ //LOGIN username <u> password <p>
            if(logged_in){ printf("[CLIENT] Already logged in\n"); continue; }
            
        
            printf("username : "); 
            fgets(username,sizeof(username),stdin); 
            trim_newline(username);
            
            printf("password : "); 
            fgets(password,sizeof(password),stdin); 
            trim_newline(password);
            
            // Gửi đúng format
            char cmd[BUF_SIZE];
            snprintf(cmd,sizeof(cmd),"LOGIN username %s password %s\r\n",username,password);
            
            send_all(sock,cmd,strlen(cmd));
            ssize_t n=recv(sock,buf,sizeof(buf)-1,0);
            if(n>0){ 
                buf[n]='\0'; 
                trim_newline(buf);
                printf("Server: %s\n", buf); 
                if(strstr(buf,"110 LOGIN_OK")) {
                    logged_in=1;
                    printf("Login successful!\n");
                }
            }
        }
        else if(choice==2){ 
            printf("username : "); 
            fgets(username,sizeof(username),stdin); 
            trim_newline(username);
            
            printf("password : "); 
            fgets(password,sizeof(password),stdin); 
            trim_newline(password);

            char cmd[BUF_SIZE];
            snprintf(cmd,sizeof(cmd),"REGISTER username %s password %s\r\n",username,password);
            
            send_all(sock,cmd,strlen(cmd));
            ssize_t n=recv(sock,buf,sizeof(buf)-1,0);
            if(n>0){ 
                buf[n]='\0'; 
                trim_newline(buf);
                printf("Server: %s\n", buf); 
            }
        }
        else if(choice==3){ // LOGOUT
            if(!logged_in){ printf("Server: You are not logged in.\n"); continue; }
            
            send_all(sock,"LOGOUT\r\n",8);
            
            ssize_t n=recv(sock,buf,sizeof(buf)-1,0);
            if(n>0){ 
                buf[n]='\0'; 
                trim_newline(buf);
                printf("Server: %s\n", buf); 
                if(strstr(buf,"180 LOGOUT_OK")) {
                    logged_in=0;
                    printf("Logout successful!\n");
                }
            }
        }
        else if(choice==4){ // LIST_PLAYERS
            // Gửi yêu cầu cho server; server sẽ trả 221 nếu client chưa đăng nhập
            printf("-> LIST_PLAYERS\n");
            send_all(sock,"LIST_PLAYERS\r\n",14);

            ssize_t n=recv(sock,buf,sizeof(buf)-1,0);
            if(n>0){ 
                buf[n]='\0'; 
                trim_newline(buf);

                if(strstr(buf,"221 LIST_FAIL not_logged_in")) {
                    printf("Server: You are not logged in.\n");
                }
                else if(strstr(buf,"100 PLAYER_LIST")) {
                    printf("Online players:\n");

                    // Parse danh sách
                    char* start = strchr(buf, '[');
                    char* end = strchr(buf, ']');

                    if(start && end && end > start) {
                        *end = '\0';
                        printf("%s\n", start + 1);
                    } else {
                        printf("(empty or malformed list)\n");
                    }
                } else if(strstr(buf,"101 PLAYER_LIST []")) {
                    printf("Server: No players online\n");
                } else {
                    printf("Server: %s\n", buf);
                }
            }
        }
        else if(choice==5){ // EXIT
            printf("Exiting...\n");
            if(logged_in) {
                send_all(sock,"LOGOUT\r\n",8);
            }
            send_all(sock,"EXIT\r\n",6);
            break; 
        }
    }

    close(sock);
    return 0;
}