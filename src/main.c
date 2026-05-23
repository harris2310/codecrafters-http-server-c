#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/ip.h>
#include <pthread.h>
#include <netinet/in.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <stdbool.h>
#include <unistd.h>
#include <dirent.h>

void *http_handler(void *args);

struct Thread_Data
{
	int client;
	char *directory_name;
};

int main(int argc, char *argv[])
{
	// Disable output buffering
	setbuf(stdout, NULL);
	setbuf(stderr, NULL);

	pthread_t tid;
	// You can use print statements as follows for debugging, they'll be visible when running tests.
	printf("Logs from your program will appear here!\n");

	// TODO: Uncomment the code below to pass the first stage
	//
	int server_fd, client_addr_len;
	struct sockaddr_in client_addr;

	server_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (server_fd == -1)
	{
		printf("Socket creation failed: %s...\n", strerror(errno));
		return 1;
	}
	char *directory;
	bool nextIsDir = false;
	if (argc > 0)
	{
		for (char **pargv = argv; *pargv != argv[argc]; pargv++)
		{
			if (nextIsDir == true)
			{
				directory = *pargv;
				break;
			}
			if (strcmp(*pargv, "--directory") == 0)
			{
				nextIsDir = true;
			}
		}
	}

	// Since the tester restarts your program quite often, setting SO_REUSEADDR
	// ensures that we don't run into 'Address already in use' errors
	int reuse = 1;
	if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0)
	{
		printf("SO_REUSEADDR failed: %s \n", strerror(errno));
		return 1;
	}

	struct sockaddr_in serv_addr = {
		.sin_family = AF_INET,
		.sin_port = htons(4221),
		.sin_addr = {htonl(INADDR_ANY)},
	};

	if (bind(server_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) != 0)
	{
		printf("Bind failed: %s \n", strerror(errno));
		return 1;
	}

	int connection_backlog = 5;
	if (listen(server_fd, connection_backlog) != 0)
	{
		printf("Listen failed: %s \n", strerror(errno));
		return 1;
	}

	printf("Waiting for a client to connect...\n");
	client_addr_len = sizeof(client_addr);
	while (1)
	{
		int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_addr_len);
		struct Thread_Data request_data =
			{
				client_fd,
				directory};
		pthread_create(&tid, NULL, http_handler, &request_data);
	}
	close(server_fd);

	return 0;
}

void *http_handler(void *args)
{

	struct Thread_Data *t = args;
	int client_fd = t->client;
	char *directory = t->directory_name;
	DIR *dir = opendir(directory);
	if (dir == NULL)
	{
		mkdir(directory, 0755);
	}
	if (client_fd > 0)
	{
		char buffer[1024];
		recv(client_fd, buffer, sizeof(buffer), 0);
		char *bufferCpy = strdup(buffer);
		char *p_tok = strtok(bufferCpy, " ");
		if (strcmp(p_tok, "GET") == 0)
		{

			char *path = strtok(NULL, " ");
			if (strcmp(path, "/") == 0)
			{
				char *response = "HTTP/1.1 200 OK\r\n\r\n";
				send(client_fd, response, strlen(response), 0);
				pthread_exit(0);
			}
			else if (strncmp(path, "/echo/", 6) == 0)
			{
				char *string_to_return = &path[6];
				size_t length_of_string = strlen(string_to_return);
				char response[1024];
				sprintf(response, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n\r\n%s", length_of_string, string_to_return);
				printf("%s", response);
				send(client_fd, response, strlen(response), 0);
				pthread_exit(0);
			}
			else if (strncmp(path, "/user-agent", 10) == 0)
			{
				char *p_buff = strtok(buffer, "\r\n");
				strtok(NULL, "\r\n");
				char *userAgentHeader = strtok(NULL, "\r\n");
				char *userAgent = strstr(userAgentHeader, "User-Agent: ");
				if (userAgent != NULL)
				{
					userAgent += strlen("User-Agent: ");
					size_t length_agent = strlen(userAgent);
					char ua_buffer[1024];
					sprintf(ua_buffer, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n\r\n%s", length_agent, userAgent);
					send(client_fd, ua_buffer, strlen(ua_buffer), 0);
					pthread_exit(0);
				}
			}
			else if (strncmp(path, "/files/", 7) == 0)
			{
				char *file_name = path + 6;
				char *complete_file_name = strcat(directory, file_name);
				FILE *file = fopen(complete_file_name, "r");
				if (file == NULL)
				{
					char *response = "HTTP/1.1 404 Not Found\r\n\r\n";
					send(client_fd, response, strlen(response), 0);
					pthread_exit(0);
				}
				char headersBuffer[1024];
				char fileBuffer[4096];
				while (fgets(fileBuffer, 100, file))
				{
				}
				sprintf(headersBuffer, "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %d\r\n\r\n", strlen(fileBuffer));
				write(client_fd, headersBuffer, strlen(headersBuffer));
				write(client_fd, fileBuffer, strlen(fileBuffer));
				pthread_exit(0); //
			}
			char *response = "HTTP/1.1 404 Not Found\r\n\r\n";
			send(client_fd, response, strlen(response), 0);
		}
		else if (strcmp(p_tok, "POST") == 0)
		{
			char *path = strtok(NULL, " ");
			if (strncmp(path, "/files/", 7) == 0)
			{
				char *file_name = path + 6;
				char complete_file_name[1024];
				snprintf(
					complete_file_name,
					sizeof(complete_file_name),
					"%s/%s",
					directory,
					file_name);
				char *init_buff = strtok(buffer, "\r\n");
				for (int i = 0; i < 5; i += 1)
				{
					strtok(NULL, "\r\n");
				}
				char *body_buff = strtok(NULL, "\r\n");
				FILE *fptr;
				fptr = fopen(complete_file_name, "w");
				fprintf(fptr, "%s", body_buff);
				fclose(fptr);
				char response_buffer[2048];
				sprintf(response_buffer, "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %d\r\n\r\n", strlen(body_buff));
				write(client_fd, response_buffer, strlen(response_buffer));
				write(client_fd, body_buff, strlen(body_buff));
				pthread_exit(0);
			}
		}
	}
}