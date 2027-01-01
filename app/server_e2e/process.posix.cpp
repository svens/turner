#include <pal/version.hpp>

#if !__pal_os_windows

#include <app/server_e2e/process.hpp>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <vector>

extern char **environ;

namespace turner::app_server_e2e
{

namespace
{

void require (bool condition, int error, const char *what)
{
	if (!condition)
	{
		throw std::system_error(error, std::system_category(), what);
	}
}

// Close-on-exec: a child holding its own end of input pipe would never see it closed
std::array<int, 2> make_pipe ()
{
	std::array<int, 2> ends{};
	require(::pipe(ends.data()) == 0, errno, "pipe");
	for (const auto end: ends)
	{
		require(::fcntl(end, F_SETFD, FD_CLOEXEC) == 0, errno, "fcntl");
	}
	return ends;
}

std::FILE *open (int end, const char *mode)
{
	auto *file = ::fdopen(end, mode);
	if (file == nullptr)
	{
		const auto error = errno;
		::close(end);
		require(false, error, "fdopen");
	}
	return file;
}

} // namespace

process::process (const std::vector<std::string> &command, capture capture)
{
	const auto input = make_pipe();
	input_.reset(open(input[1], "w"));
	const auto output = make_pipe();
	output_.reset(open(output[0], "r"));

	std::vector<char *> args;
	args.reserve(command.size() + 1);
	for (const auto &arg: command)
	{
		args.push_back(const_cast<char *>(arg.c_str()));
	}
	args.push_back(nullptr);

	::posix_spawn_file_actions_t actions;
	::posix_spawn_file_actions_init(&actions);
	::posix_spawn_file_actions_adddup2(&actions, input[0], STDIN_FILENO);
	::posix_spawn_file_actions_adddup2(&actions, output[1], STDOUT_FILENO);
	if (capture == capture::output_and_error)
	{
		::posix_spawn_file_actions_adddup2(&actions, output[1], STDERR_FILENO);
	}
	::pid_t pid = 0;
	const auto error = ::posix_spawn(&pid, args.front(), &actions, nullptr, args.data(), environ);
	::posix_spawn_file_actions_destroy(&actions);

	::close(input[0]);
	::close(output[1]);
	require(error == 0, error, args.front());
	child_ = pid;
}

process::~process () = default;

int process::wait () const
{
	int status = 0;
	require(::waitpid(static_cast<::pid_t>(child_), &status, 0) != -1, errno, "waitpid");
	return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
}

void process::signal (int number) const
{
	require(::kill(static_cast<::pid_t>(child_), number) == 0, errno, "kill");
}

void process::kill () const noexcept
{
	::kill(static_cast<::pid_t>(child_), SIGKILL);
}

} // namespace turner::app_server_e2e

#endif // !__pal_os_windows
