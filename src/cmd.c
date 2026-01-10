// SPDX-License-Identifier: BSD-3-Clause

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "cmd.h"
#include "utils.h"

#define READ		0
#define WRITE		1

/**
 * Internal change-directory command.
 */
static bool shell_cd(word_t *dir)
{
	if (dir == NULL)
		return true;

	char *char_dir = get_word(dir);
	int ret = chdir((const char *) char_dir);

	free(char_dir);
	if (ret == -1) {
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
	return SHELL_EXIT;
}

void free_argv(char **argv, int len)
{
	for (int i = 0; i < len; i++)
		free(argv[i]);
	free(argv);
}

void restore_fds(int restore_stdin, int restore_stderr, int restore_stdout)
{
	if (restore_stdin != -1) {
		dup2(restore_stdin, STDIN_FILENO);
		close(restore_stdin);
	}
	if (restore_stderr != -1) {
		dup2(restore_stderr, STDERR_FILENO);
		close(restore_stderr);
	}
	if (restore_stdout != -1) {
		dup2(restore_stdout, STDOUT_FILENO);
		close(restore_stdout);
	}
}

/**
 * Parse a simple command (internal, environment variable assignment,
 * external command).
 */
static int parse_simple(simple_command_t *s, int level, command_t *father)
{
	int restore_stdin = -1, restore_stdout = -1, restore_stderr = -1;

	if (s == NULL || s->verb == NULL) {
		perror("no command");
		exit(EXIT_FAILURE);
	}

	if (s->in != NULL) {
		restore_stdin = dup(STDIN_FILENO);
		char *in_filename = get_word(s->in);
		int fd = open(in_filename, O_RDONLY);

		dup2(fd, STDIN_FILENO);
		close(fd);
		free(in_filename);
	}
	if (s->out != NULL && s->out == s->err) {
		restore_stderr = dup(STDERR_FILENO);
		restore_stdout = dup(STDOUT_FILENO);
		char *filename = get_word(s->out);
		int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

		dup2(fd, STDERR_FILENO);
		dup2(fd, STDOUT_FILENO);
		free(filename);
		close(fd);
	} else {
		if (s->err != NULL) {
			restore_stderr = dup(STDERR_FILENO);
			char *err_filename = get_word(s->err);
			int fd;

			if (s->io_flags & IO_ERR_APPEND)
				fd = open(err_filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
			else
				fd = open(err_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

			dup2(fd, STDERR_FILENO);
			close(fd);
			free(err_filename);
		}
		if (s->out != NULL) {
			restore_stdout = dup(STDOUT_FILENO);
			char *out_filename = get_word(s->out);
			int fd;

			if (s->io_flags & IO_OUT_APPEND)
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

	if (strcmp(command, "exit") == 0 || strcmp(command, "quit") == 0) {
		free(command);
		restore_fds(restore_stdin, restore_stderr, restore_stdout);
		return shell_exit();
	} else if (strcmp(command, "cd") == 0) {
		bool ret_cd = shell_cd(s->params);

		free(command);
		restore_fds(restore_stdin, restore_stderr, restore_stdout);
		if (ret_cd == true)
			ret_status = 0;
		else
			ret_status = 1;
		return ret_status;
	} else if (strcmp(command, "pwd") == 0) {
		char *working_dir = getcwd(NULL, 0);

		printf("%s\n", working_dir);
		fflush(stdout);
		free(working_dir);
		free(command);
		restore_fds(restore_stdin, restore_stderr, restore_stdout);
		return ret_status;
	}

	/* TODO: If variable assignment, execute the assignment and return
	 * the exit status.
	 */
	bool assignment = false;

	if (strchr(command, '='))
		assignment = true;

	free(command);

	if (assignment) {
		const char *env_var_name = s->verb->string;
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

	if (pid == 0) {
		//manage redirections
		if (s->in != NULL) {
			char *in_filename = get_word(s->in);
			int fd = open(in_filename, O_RDONLY);

			dup2(fd, STDIN_FILENO);
			close(fd);
			free(in_filename);
		}
		if (s->out != NULL && s->out == s->err) {
			char *filename = get_word(s->out);
			int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

			dup2(fd, STDERR_FILENO);
			dup2(fd, STDOUT_FILENO);
			free(filename);
			close(fd);
		} else {
			if (s->err != NULL) {
				char *err_filename = get_word(s->err);
				int fd;

				if (s->io_flags & IO_ERR_APPEND)
					fd = open(err_filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
				else
					fd = open(err_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

				dup2(fd, STDERR_FILENO);
				close(fd);
				free(err_filename);
			}
			if (s->out != NULL) {
				char *out_filename = get_word(s->out);
				int fd;

				if (s->io_flags & IO_OUT_APPEND)
					fd = open(out_filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
				else
					fd = open(out_filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);

				dup2(fd, STDOUT_FILENO);
				close(fd);
				free(out_filename);
			}
		}

		int ret = execvp(argv[0], argv);

		if (ret < 0) {
			fprintf(stderr, "Execution failed for '%s'\n", argv[0]);
			fflush(stderr);
			exit(ret);
		}
	} else {
		waitpid(pid, &status, 0);
		free_argv(argv, len);
		ret_status = WEXITSTATUS(status);
	}

	restore_fds(restore_stdin, restore_stderr, restore_stdout);

	return ret_status;
}

/**
 * Process two commands in parallel, by creating two children.
 */
static bool run_in_parallel(command_t *cmd1, command_t *cmd2, int level,
		command_t *father)
{
	int status1, status2;

	pid_t pid1 = fork();

	if (pid1 == 0) {
		int ret = parse_command(cmd1, level, father);

		exit(ret);
	}
	pid_t pid2 = fork();

	if (pid2 == 0) {
		int ret = parse_command(cmd2, level, father);

		exit(ret);
	}
	waitpid(pid1, &status1, 0);
	waitpid(pid2, &status2, 0);

	return WEXITSTATUS(status2);
}

/**
 * Run commands by creating an anonymous pipe (cmd1 | cmd2).
 */
static bool run_on_pipe(command_t *cmd1, command_t *cmd2, int level,
		command_t *father)
{
	int status1, status2;
	int fd[2];

	pipe(fd);
	pid_t pid1 = fork();

	if (pid1 == 0) {
		close(fd[0]);
		dup2(fd[1], STDOUT_FILENO);
		close(fd[1]);
		int ret = parse_command(cmd1, level, father);

		exit(ret);
	}

	pid_t pid2 = fork();

	if (pid2 == 0) {
		close(fd[1]);
		dup2(fd[0], STDIN_FILENO);
		close(fd[0]);
		int ret = parse_command(cmd2, level, father);

		exit(ret);
	}

	close(fd[0]);
	close(fd[1]);
	waitpid(pid1, &status1, 0);
	waitpid(pid2, &status2, 0);

	return WEXITSTATUS(status2);
}

/**
 * Parse and execute a command.
 */
int parse_command(command_t *c, int level, command_t *father)
{
	int ret_val;

	if (c->op == OP_NONE) {
		ret_val = parse_simple(c->scmd, level, father);
		return ret_val;
	}

	switch (c->op) {
	case OP_SEQUENTIAL:
		parse_command(c->cmd1, level + 1, c);
		ret_val = parse_command(c->cmd2, level + 1, c);
		return ret_val;

	case OP_PARALLEL:
		ret_val = run_in_parallel(c->cmd1, c->cmd2, level + 1, c);
		return ret_val;

	case OP_CONDITIONAL_NZERO:
		ret_val = parse_command(c->cmd1, level + 1, c);
		if (ret_val != 0)
			ret_val = parse_command(c->cmd2, level + 1, c);
		return ret_val;

	case OP_CONDITIONAL_ZERO:
		ret_val = parse_command(c->cmd1, level + 1, c);
		if (ret_val == 0)
			ret_val = parse_command(c->cmd2, level + 1, c);
		return ret_val;

	case OP_PIPE:
		ret_val = run_on_pipe(c->cmd1, c->cmd2, level + 1, c);
		return ret_val;

	default:
		return SHELL_EXIT;
	}

	return ret_val;
}

