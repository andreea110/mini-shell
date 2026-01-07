// SPDX-License-Identifier: BSD-3-Clause

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>

#include "cmd.h"
#include "utils.h"

#define READ		0
#define WRITE		1

/**
 * Internal change-directory command.
 */
static bool shell_cd(word_t *dir)
{
	/* TODO: Execute cd. */
	if(dir == NULL) {
		return true;
	}
	char* char_dir = get_word(dir);
	int ret = chdir((const char *) char_dir);
	free(char_dir);
	if(ret == -1) {
		perror("chdir");
		return false;
	}
	return true;
}

/**
 * Internal exit/quit command.
 */
static int shell_exit(void)
{
	/* TODO: Execute exit/quit. */

	//return 0; /* TODO: Replace with actual exit code. */
	return SHELL_EXIT;
}

void free_argv(char **argv, int len) {
	for(int i = 0; i < len; i++)
		free(argv[i]);
	free(argv);
}

void restore_fds(int stdin, int stderr, int stdout){
	if(stdin != -1) {
		dup2(stdin, STDIN_FILENO);
		close(stdin);
	}
	if(stderr != -1){
		dup2(stderr, STDERR_FILENO);
		close(stderr);
	}
	if(stdout != -1){
		dup2(stdout, STDOUT_FILENO);
		close(stdout);
	}
}

/**
 * Parse a simple command (internal, environment variable assignment,
 * external command).
 */
static int parse_simple(simple_command_t *s, int level, command_t *father)
{
	int stdin = -1, stdout = -1, stderr = -1;
	/* TODO: Sanity checks. */
	if(s == NULL || s->verb == NULL) {
		perror("no command");
		exit(EXIT_FAILURE);
	}

	if(s->in != NULL) {
		stdin = dup(STDIN_FILENO);
		char* in_filename = get_word(s->in);
		int fd = open(in_filename, O_RDONLY);
		dup2(fd, STDIN_FILENO);
		close(fd);
		free(in_filename);
	} 	
	if(s->out != NULL && s->out == s->err) {
		stderr = dup(STDERR_FILENO);
		stdout = dup(STDOUT_FILENO);
		char *filename = get_word(s->out);
		int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		dup2(fd, STDERR_FILENO);
		dup2(fd, STDOUT_FILENO);
		free(filename);
		close(fd);
	} else {
		if(s->err != NULL) {
			stderr = dup(STDERR_FILENO);
			char *err_filename = get_word(s->err);
			int fd;
			if(s->io_flags & IO_ERR_APPEND)
				fd = open(err_filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
			else
				fd = open(err_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

			dup2(fd, STDERR_FILENO);
			close(fd);
			free(err_filename);
		}
		if(s->out != NULL) {
			stdout = dup(STDOUT_FILENO);
			char *out_filename = get_word(s->out);
			int fd;
			if(s->io_flags & IO_OUT_APPEND)
				fd = open(out_filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
			else
				fd = open(out_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

			dup2(fd, STDOUT_FILENO);
			close(fd);
			free(out_filename);
		}
	}

	int ret_status = 0;

	/* TODO: If builtin command, execute the command. */
	char *command = get_word(s->verb);
	if(strcmp(command, "exit") == 0 || strcmp(command, "quit") == 0) {
		free(command);
		restore_fds(stdin, stderr, stdout);
		return shell_exit();
	} else if(strcmp(command, "cd") == 0){
		bool ret_cd = shell_cd(s->params);
		free(command);
		restore_fds(stdin, stderr, stdout);
		if(ret_cd == true) {
			ret_status = 0;
		} else {
			ret_status = 1;
		}
		return ret_status;
	} else if(strcmp(command, "pwd") == 0){
		char* working_dir = getcwd(NULL, 0);
		printf("%s\n", working_dir);
		free(working_dir);
		free(command);
		restore_fds(stdin, stderr, stdout);
		return ret_status;
	}

	/* TODO: If variable assignment, execute the assignment and return
	 * the exit status.
	 */
	bool assignment = false;
	if(strchr(command, '='))
		assignment = true;

	free(command);

	if(assignment) {
	char* env_var_name = s->verb->string;
	char *value = get_word(s->verb->next_part->next_part);
	setenv(env_var_name, value, 1);
	free(value);
	return ret_status;
	}

	/* TODO: If external command:
	 *   1. Fork new process
	 *     2c. Perform redirections in child
	 *     3c. Load executable in child
	 *   2. Wait for child
	 *   3. Return exit status
	 */
	int len = 0;
	int status;
	char **argv = get_argv(s, &len);
	pid_t pid = fork();
	if(pid == 0){
	//manage redirections
	if(s->in != NULL) {
		char* in_filename = get_word(s->in);
		int fd = open(in_filename, O_RDONLY);
		dup2(fd, STDIN_FILENO);
		close(fd);
		free(in_filename);
	}
	if(s->out != NULL && s->out == s->err) {
		char *filename = get_word(s->out);
		int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		dup2(fd, STDERR_FILENO);
		dup2(fd, STDERR_FILENO);
		free(filename);
		close(fd);
	} else {
	if(s->err != NULL) {
		char *err_filename = get_word(s->err);
		int fd;
		if(s->io_flags & IO_ERR_APPEND)
			fd = open(err_filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
		else
			fd = open(err_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

		dup2(fd, STDERR_FILENO);
		close(fd);
		free(err_filename);
	}
	if(s->out != NULL) {
		char *out_filename = get_word(s->out);
		int fd;
		if(s->io_flags & IO_OUT_APPEND)
			fd = open(out_filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
		else
			fd = open(out_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

		dup2(fd, STDOUT_FILENO);
		close(fd);
		free(out_filename);
	}
}

		int ret = execvp(argv[0], argv);
		if(ret < 0) {
			perror("execvp");
			exit(EXIT_FAILURE);
		} 
	} else {
			waitpid(pid, &status, 0);
			free_argv(argv, len);
			ret_status = WEXITSTATUS(status);
	}

	restore_fds(stdin, stderr, stdout);

	//return 0; /* TODO: Replace with actual exit status. */
	return ret_status;
}

/**
 * Process two commands in parallel, by creating two children.
 */
static bool run_in_parallel(command_t *cmd1, command_t *cmd2, int level,
		command_t *father)
{
	/* TODO: Execute cmd1 and cmd2 simultaneously. */
	int status1, status2;

	pid_t pid1 = fork();
	if(pid1 == 0) {
		parse_command(cmd1, level, father);
		exit(0);
	} 
	pid_t pid2 = fork();
	if(pid2 == 0) {
		parse_command(cmd2, level, father);
		exit(0);
	} 
	waitpid(pid1, &status1, 0);
	waitpid(pid2, &status2, 0);

	return WEXITSTATUS(status2); /* TODO: Replace with actual exit status. */
}

/**
 * Run commands by creating an anonymous pipe (cmd1 | cmd2).
 */
static bool run_on_pipe(command_t *cmd1, command_t *cmd2, int level,
		command_t *father)
{
	/* TODO: Redirect the output of cmd1 to the input of cmd2. */

	return true; /* TODO: Replace with actual exit status. */
}

/**
 * Parse and execute a command.
 */
int parse_command(command_t *c, int level, command_t *father)
{
	/* TODO: sanity checks */

	int ret_val;
	if (c->op == OP_NONE) {
		/* TODO: Execute a simple command. */
		ret_val = parse_simple(c->scmd, level, father);
		return ret_val;

		//return 0; /* TODO: Replace with actual exit code of command. */
	}

	switch (c->op) {
	case OP_SEQUENTIAL:
		/* TODO: Execute the commands one after the other. */
		parse_command(c->cmd1, level + 1, c);
		ret_val = parse_command(c->cmd2, level + 1, c);
		return ret_val;
		break;

	case OP_PARALLEL:
		/* TODO: Execute the commands simultaneously. */
		ret_val = run_in_parallel(c->cmd1, c->cmd2, level + 1, c);
		break;

	case OP_CONDITIONAL_NZERO:
		/* TODO: Execute the second command only if the first one
		 * returns non zero.
		 */
		ret_val = parse_command(c->cmd1, level + 1, c);
		if(ret_val != 0)
			ret_val = parse_command(c->cmd2, level + 1, c);
		return ret_val;
		break;

	case OP_CONDITIONAL_ZERO:
		/* TODO: Execute the second command only if the first one
		 * returns zero.
		 */
		ret_val = parse_command(c->cmd1, level + 1, c);
		if(ret_val == 0)
			ret_val = parse_command(c->cmd2, level + 1, c);
		return ret_val;
		break;

	case OP_PIPE:
		/* TODO: Redirect the output of the first command to the
		 * input of the second.
		 */
		break;

	default:
		return SHELL_EXIT;
	}

	return 0; /* TODO: Replace with actual exit code of command. */
}
