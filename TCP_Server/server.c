#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <pthread.h>
#include <time.h>

#define PORT 8888
#define MAX_CLIENTS 100
#define BUFFER_SIZE 1024
#define MAX_USERNAME 50
#define MAX_PASSWORD 50
#define MAX_USERS 1000

// User structure đơn giản
typedef struct {
    char username[MAX_USERNAME];
    char password[MAX_PASSWORD];
    int elo;
    int logged_in;
    int client_socket;
    time_t last_activity;
} User;

// Biến toàn cục
User users[MAX_USERS];
int user_count = 0;
pthread_mutex_t users_mutex = PTHREAD_MUTEX_INITIALIZER;

// Hàm tiện ích
void trim_newline(char *str) {
    int len = strlen(str);
    if (len > 0 && str[len-1] == '\n') {
        str[len-1] = '\0';
    }
    if (len > 1 && str[len-2] == '\r') {
        str[len-2] = '\0';
    }
}

// Tìm người dùng theo username
User* find_user(const char* username) {
    for (int i = 0; i < user_count; i++) {
        if (strcmp(users[i].username, username) == 0) {
            return &users[i];
        }
    }
    return NULL;
}

// Tìm người dùng theo socket
User* find_user_by_socket(int client_socket) {
    for (int i = 0; i < user_count; i++) {
        if (users[i].client_socket == client_socket && users[i].logged_in) {
            return &users[i];
        }
    }
    return NULL;
}

// Tải người dùng từ file khi server khởi động
void load_users_from_file() {
    FILE* file = fopen("user.txt", "r");
    if (file == NULL) {
        printf("No user.txt file found. Starting with empty user database.\n");
        return;
    }
    
    char username[MAX_USERNAME];
    char password[MAX_PASSWORD];
    int elo;
    
    while (fscanf(file, "%s %s %d", username, password, &elo) == 3 && user_count < MAX_USERS) {
        strcpy(users[user_count].username, username);
        strcpy(users[user_count].password, password);
        users[user_count].elo = elo;
        users[user_count].logged_in = 0;
        users[user_count].client_socket = -1;
        users[user_count].last_activity = time(NwULL);
        user_count++;
    }
    
    fclose(file);
    printf("Loaded %d users from user.txt\n", user_count);
}

// Đăng ký người dùng mới với elo mặc định 1000
void handle_register(int client_socket, char* buffer) {
    char username[MAX_USERNAME];
    char password[MAX_PASSWORD];
    
    // Phân tích: REGISTER username <u> password <p>
    if (sscanf(buffer, "REGISTER username %s password %s", username, password) != 2) {
        send(client_socket, "400 REGISTER_FAIL invalid_format\r\n", 33, 0);
        return;
    }
    
    // Kiểm tra trường rỗng
    if (strlen(username) == 0 || strlen(password) == 0) {
        send(client_socket, "201 REGISTER_FAIL empty_field\r\n", 31, 0);
        return;
    }
    
    pthread_mutex_lock(&users_mutex);
    
    // Kiểm tra username đã tồn tại
    if (find_user(username) != NULL) {
        pthread_mutex_unlock(&users_mutex);
        send(client_socket, "200 REGISTER_FAIL user_exists\r\n", 31, 0);
        return;
    }
    
    // Thêm người dùng mới
    if (user_count < MAX_USERS) {
        strcpy(users[user_count].username, username);
        strcpy(users[user_count].password, password);
        users[user_count].elo = 1000;
        users[user_count].logged_in = 0;
        users[user_count].client_socket = -1;
        users[user_count].last_activity = time(NULL);
        user_count++;
        
        // Ghi vào user.txt với định dạng: username password elo
        FILE* file = fopen("user.txt", "a");
        if (file) {
            fprintf(file, "%s %s %d\n", username, password, 1000);
            fclose(file);
            pthread_mutex_unlock(&users_mutex);
            send(client_socket, "120 REGISTER_OK\r\n", 18, 0);
        } else {
            pthread_mutex_unlock(&users_mutex);
            send(client_socket, "420 LOG_FAIL write_error\r\n", 26, 0);
        }
    } else {
        pthread_mutex_unlock(&users_mutex);
        send(client_socket, "500 SERVER_ERROR\r\n", 19, 0);
    }
}

// Đăng nhập - đọc từ user.txt (username password elo)
void handle_login(int client_socket, char* buffer) {
    char username[MAX_USERNAME];
    char password[MAX_PASSWORD];
    
    // Phân tích: LOGIN username <u> password <p>
    if (sscanf(buffer, "LOGIN username %s password %s", username, password) != 2) {
        send(client_socket, "400 LOGIN_FAIL invalid_format\r\n", 31, 0);
        return;
    }
    
    // Kiểm tra trường rỗng
    if (strlen(username) == 0 || strlen(password) == 0) {
        send(client_socket, "212 LOGIN_FAIL empty_field\r\n", 28, 0);
        return;
    }
    
    pthread_mutex_lock(&users_mutex);
    
    // Kiểm tra user đã có trong bộ nhớ
    User* user = find_user(username);
    
    if (user == NULL) {
        // Nếu user chưa có trong bộ nhớ, kiểm tra trong file
        FILE* file = fopen("user.txt", "r");
        if (file == NULL) {
            pthread_mutex_unlock(&users_mutex);
            send(client_socket, "210 LOGIN_FAIL wrong_username\r\n", 31, 0);
            return;
        }
        
        char file_user[MAX_USERNAME];
        char file_pass[MAX_PASSWORD];
        int elo;
        int found = 0;
        
        // Đọc file theo dòng: username password elo
        while (fscanf(file, "%s %s %d", file_user, file_pass, &elo) == 3) {
            if (strcmp(file_user, username) == 0) {
                found = 1;
                if (strcmp(file_pass, password) == 0) {
                    // Thêm user vào bộ nhớ
                    if (user_count < MAX_USERS) {
                        strcpy(users[user_count].username, username);
                        strcpy(users[user_count].password, password);
                        users[user_count].elo = elo;
                        users[user_count].logged_in = 1;
                        users[user_count].client_socket = client_socket;
                        users[user_count].last_activity = time(NULL);
                        user = &users[user_count];
                        user_count++;
                        fclose(file);
                        break;
                    } else {
                        fclose(file);
                        pthread_mutex_unlock(&users_mutex);
                        send(client_socket, "500 SERVER_ERROR\r\n", 19, 0);
                        return;
                    }
                } else {
                    fclose(file);
                    pthread_mutex_unlock(&users_mutex);
                    send(client_socket, "211 LOGIN_FAIL wrong_password\r\n", 31, 0);
                    return;
                }
            }
        }
        
        fclose(file);
        
        if (!found) {
            pthread_mutex_unlock(&users_mutex);
            send(client_socket, "210 LOGIN_FAIL wrong_username\r\n", 31, 0);
            return;
        }
    } else {
        // User đã tồn tại trong bộ nhớ
        // Kiểm tra đã đăng nhập ở nơi khác
        if (user->logged_in) {
            pthread_mutex_unlock(&users_mutex);
            send(client_socket, "213 LOGIN_FAIL already_logged_in\r\n", 35, 0);
            return;
        }
        
        // Kiểm tra mật khẩu
        if (strcmp(user->password, password) != 0) {
            pthread_mutex_unlock(&users_mutex);
            send(client_socket, "211 LOGIN_FAIL wrong_password\r\n", 31, 0);
            return;
        }
        
        // Đăng nhập thành công
        user->logged_in = 1;
        user->client_socket = client_socket;
        user->last_activity = time(NULL);
    }
    
    pthread_mutex_unlock(&users_mutex);
    send(client_socket, "110 LOGIN_OK\r\n", 14, 0);
}

// Đăng xuất
void handle_logout(int client_socket, char* buffer) {
    pthread_mutex_lock(&users_mutex);
    User* user = find_user_by_socket(client_socket);
    
    if (user == NULL) {
        pthread_mutex_unlock(&users_mutex);
        send(client_socket, "220 LOGOUT_FAIL not_logged_in\r\n", 31, 0);
        return;
    }
    
    // Logout
    user->logged_in = 0;
    user->client_socket = -1;
    pthread_mutex_unlock(&users_mutex);
    
    send(client_socket, "180 LOGOUT_OK\r\n", 15, 0);
}

// Danh sách người chơi đang trực tuyến
void handle_list_players(int client_socket) {
    pthread_mutex_lock(&users_mutex);
    
    User* current_user = find_user_by_socket(client_socket);
    if (current_user == NULL) {
        pthread_mutex_unlock(&users_mutex);
        send(client_socket, "221 LIST_FAIL not_logged_in\r\n", 29, 0);
        return;
    }
    
    char response[BUFFER_SIZE] = "100 PLAYER_LIST [";
    char temp[100];
    int first = 1;
    
    for (int i = 0; i < user_count; i++) {
        if (users[i].logged_in && users[i].client_socket != client_socket) {
            if (!first) {
                strcat(response, ",");
            }
            snprintf(temp, sizeof(temp), "%s(%d)", users[i].username, users[i].elo);
            strcat(response, temp);
            first = 0;
        }
    }
    
    strcat(response, "]\r\n");
    
    if (first) { // Không có ai đăng nhập
        send(client_socket, "101 PLAYER_LIST []\r\n", 20, 0);
    } else {
        send(client_socket, response, strlen(response), 0);
    }
    
    pthread_mutex_unlock(&users_mutex);
}

// Xử lý kết nối client
void* handle_client(void* arg) {
    int client_socket = *(int*)arg;
    free(arg);
    
    char buffer[BUFFER_SIZE];
    
    while (1) {
        memset(buffer, 0, BUFFER_SIZE);
        int bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
        
        if (bytes_received <= 0) {
            // Client disconnected
            pthread_mutex_lock(&users_mutex);
            User* user = find_user_by_socket(client_socket);
            if (user) {
                user->logged_in = 0;
                user->client_socket = -1;
            }
            pthread_mutex_unlock(&users_mutex);
            close(client_socket);
            pthread_exit(NULL);
        }
        
        trim_newline(buffer);
        
        // Xử lý lệnh
        if (strncmp(buffer, "REGISTER", 8) == 0) {
            handle_register(client_socket, buffer);
        }
        else if (strncmp(buffer, "LOGIN", 5) == 0) {
            handle_login(client_socket, buffer);
        }
        else if (strncmp(buffer, "LOGOUT", 6) == 0) {
            handle_logout(client_socket, buffer);
        }
        else if (strncmp(buffer, "LIST_PLAYERS", 12) == 0) {
            handle_list_players(client_socket);
        }
        else if (strncmp(buffer, "EXIT", 4) == 0) {
            break;
        }
        else {
            send(client_socket, "400 UNKNOWN_COMMAND\r\n", 22, 0);
        }
    }
    
    pthread_mutex_lock(&users_mutex);
    User* user = find_user_by_socket(client_socket);
    if (user) {
        user->logged_in = 0;
        user->client_socket = -1;
    }
    pthread_mutex_unlock(&users_mutex);
    
    close(client_socket);
    return NULL;
}

// Hàm main của server
int main() {
    int server_fd, client_socket;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);
    
    // Tải người dùng có sẵn từ file
    load_users_from_file();
    
    // Tạo socket
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }
    
    // Cấu hình server
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) {
        perror("Setsockopt failed");
        close(server_fd);
        exit(EXIT_FAILURE);
    }
    
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);
    
    // Bind (gán địa chỉ)
    if (bind(server_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        close(server_fd);
        exit(EXIT_FAILURE);
    }
    
    // Lắng nghe
    if (listen(server_fd, MAX_CLIENTS) < 0) {
        perror("Listen failed");
        close(server_fd);
        exit(EXIT_FAILURE);
    }
    
    printf("Server listening on port %d\n", PORT);
    
    // Chấp nhận kết nối
    while (1) {
        client_socket = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
        if (client_socket < 0) {
            perror("Accept failed");
            continue;
        }
        
        printf("New client connected: %s:%d\n", 
               inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
        
        // Tạo luồng xử lý client
        pthread_t client_thread;
        int* client_sock_ptr = malloc(sizeof(int));
        *client_sock_ptr = client_socket;
        
        pthread_create(&client_thread, NULL, handle_client, client_sock_ptr);
        pthread_detach(client_thread);
    }
    
    close(server_fd);
    return 0;
}