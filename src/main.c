#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/ip.h>
#include <zlib.h>
#include <pthread.h>
#include <netinet/in.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <stdbool.h>
#include <unistd.h>
#include <dirent.h>
#include <ctype.h>

void hexdump(const void *data, size_t size)
{
	const unsigned char *p = data;

	for (size_t i = 0; i < size; i += 16)
	{

		/* offset */
		printf("%08zx  ", i);

		/* hex bytes */
		for (size_t j = 0; j < 16; j++)
		{
			if (i + j < size)
				printf("%02x ", p[i + j]);
			else
				printf("   ");

			if (j == 7)
				printf(" ");
		}

		printf(" |");

		/* ascii */
		for (size_t j = 0; j < 16 && i + j < size; j++)
		{
			unsigned char c = p[i + j];
			printf("%c", isprint(c) ? c : '.');
		}

		printf("|\n");
	}
}

void *http_handler(void *args);

struct Thread_Data
{
	int client;
	char *directory_name;
};

typedef struct
{
	char method[8];
	char path[256];
	char http_version[16];

	char user_agent[256];
	char accept_encoding[256];

	char *body;
	size_t content_length;

} HttpRequest;

bool parse_request(char *buffer, HttpRequest *req)
{
	memset(req, 0, sizeof(HttpRequest));

	// Find body
	char *body = strstr(buffer, "\r\n\r\n");

	if (body != NULL)
	{
		body += 4;
		req->body = body;
	}

	// Parse request line
	char *line = strtok(buffer, "\r\n");

	if (line == NULL)
	{
		return false;
	}

	sscanf(
		line,
		"%7s %255s %15s",
		req->method,
		req->path,
		req->http_version);

	// Parse headers
	while ((line = strtok(NULL, "\r\n")) != NULL)
	{
		// Empty line = end of headers
		if (strlen(line) == 0)
		{
			break;
		}

		if (strncmp(line, "User-Agent: ", 12) == 0)
		{
			strncpy(
				req->user_agent,
				line + 12,
				sizeof(req->user_agent) - 1);
		}

		else if (strncmp(line, "Accept-Encoding: ", 17) == 0)
		{
			strncpy(
				req->accept_encoding,
				line + 17,
				sizeof(req->accept_encoding) - 1);
		}

		else if (strncmp(line, "Content-Length: ", 16) == 0)
		{
			req->content_length = atoi(line + 16);
		}
	}

	return true;
}

void trim(char *s)
{

	// Two pointers initially at the beginning
	int i = 0, j = 0;

	// Skip leading spaces
	while (s[i] == ' ')
		i++;

	// Shift the characters of string to remove
	// leading spaces
	while (s[j++] = s[i++])
		;
}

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

		struct Thread_Data *request_data = malloc(sizeof(struct Thread_Data));

		request_data->client = client_fd;
		request_data->directory_name = directory;

		pthread_create(&tid, NULL, http_handler, request_data);
		pthread_detach(tid);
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
		ssize_t received = recv(client_fd, buffer, sizeof(buffer) - 1, 0);

		if (received <= 0)
		{
			close(client_fd);
			pthread_exit(0);
		}
		buffer[received] = '\0';
		HttpRequest req;

		if (!parse_request(buffer, &req))
		{
			close(client_fd);
			pthread_exit(0);
		}
		if (strcmp(req.method, "GET") == 0)
		{
			if (strcmp(req.path, "/") == 0)
			{
				char *response = "HTTP/1.1 200 OK\r\n\r\n";
				send(client_fd, response, strlen(response), 0);
				close(client_fd);
				pthread_exit(0);
			}
			else if (strncmp(req.path, "/echo/", 6) == 0)
			{
				char *encodingRow = strstr(buffer, "Accept-Encoding: ");
				char *string_to_return = &req.path[6];
				size_t length_of_string = strlen(string_to_return);
				char response[4096];
				size_t response_ptr = 0;

				if (req.accept_encoding && strstr(req.accept_encoding, "gzip"))
				{
					int written = sprintf(response, "HTTP/1.1 200 OK\r\nContent-Type: text/plain");
					response_ptr += written;
					int gzip_written = snprintf(response + response_ptr, sizeof(response) - response_ptr, "\r\nContent-Encoding: gzip");
					response_ptr += gzip_written;
					z_stream strm;

					memset(&strm, 0, sizeof(strm));

					// Initialize compressor
					if (deflateInit2(
							&strm,
							Z_DEFAULT_COMPRESSION,
							Z_DEFLATED,
							15 + 16, // gzip format
							8,
							Z_DEFAULT_STRATEGY) != Z_OK)
					{
						printf("deflateInit failed\n");
						close(client_fd);
						pthread_exit(0);
					}

					// Input data
					strm.next_in = (Bytef *)string_to_return;
					strm.avail_in = strlen(string_to_return) + 1;

					// Output buffer
					unsigned char out[2048];

					strm.next_out = out;
					strm.avail_out = sizeof(out);

					// Compress
					int result = deflate(&strm, Z_FINISH);

					if (result != Z_STREAM_END)
					{
						printf("deflate failed: %d\n", strm);
						deflateEnd(&strm);
						close(client_fd);
						pthread_exit(0);
					}

					size_t compressed_size = strm.total_out;

					hexdump(out, compressed_size);
					int response_body = snprintf(response + response_ptr, sizeof(response) - response_ptr, "\r\nContent-Length: %d\r\n\r\n", compressed_size);
					write(client_fd, response, strlen(response));
					write(client_fd, out, compressed_size);
				}
				else
				{
					int written = sprintf(response, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu", length_of_string);
					response_ptr += written;
					int response_body = snprintf(response + response_ptr, sizeof(response) - response_ptr, "\r\n\r\n%s", string_to_return);
					printf("%s", response);
					send(client_fd, response, strlen(response), 0);
				}
			}
			else if (strncmp(req.path, "/user-agent", 10) == 0)
			{
				if (req.user_agent != NULL)
				{
					printf("%s", req.user_agent);
					char ua_buffer[4096];
					sprintf(ua_buffer, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n\r\n%s", strlen(req.user_agent), req.user_agent);
					send(client_fd, ua_buffer, strlen(ua_buffer), 0);
					close(client_fd);
					pthread_exit(0);
				}
			}
			else if (strncmp(req.path, "/files", 6) == 0)
			{
				char *file_name = req.path + 6;
				char complete_file_name[1024];

				snprintf(
					complete_file_name,
					sizeof(complete_file_name),
					"%s/%s",
					directory,
					file_name);
				FILE *file = fopen(complete_file_name, "r");
				if (file == NULL)
				{
					char *response = "HTTP/1.1 404 Not Found\r\n\r\n";
					send(client_fd, response, strlen(response), 0);
					close(client_fd);
					pthread_exit(0);
				}
				char headersBuffer[1024];
				char fileBuffer[4096];
				size_t bytes_read = fread(fileBuffer, 1, sizeof(fileBuffer), file);
				sprintf(headersBuffer, "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %d\r\n\r\n", strlen(fileBuffer));
				write(client_fd, headersBuffer, strlen(headersBuffer));
				write(client_fd, fileBuffer, strlen(fileBuffer));
			}
			char *response = "HTTP/1.1 404 Not Found\r\n\r\n";
			send(client_fd, response, strlen(response), 0);
		}
		else if (strcmp(req.method, "POST") == 0)
		{
			if (strncmp(req.path, "/files/", 7) == 0)
			{
				char *file_name = req.path + 6;
				char complete_file_name[1024];
				snprintf(
					complete_file_name,
					sizeof(complete_file_name),
					"%s/%s",
					directory,
					file_name);

				if (req.body)
				{
					FILE *fptr;
					fptr = fopen(complete_file_name, "w");
					fprintf(fptr, "%s", req.body);
					fclose(fptr);
					char response_buffer[2048];
					char final_response[4096];
					int response_len = snprintf(
						final_response,
						sizeof(final_response),
						"HTTP/1.1 201 Created\r\n\r\n",
						strlen(req.body),
						req.body);

					send(client_fd, final_response, response_len, 0);
				}
			}
		}
		close(client_fd);
		pthread_exit(0);
	}
}