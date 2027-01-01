#include <pal/version.hpp>

#if __pal_os_windows

#include <app/server_e2e/process.hpp>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <string>
#include <system_error>
#include <vector>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace turner::app_server_e2e
{

namespace
{

void require (bool condition, const char *what)
{
	if (!condition)
	{
		throw std::system_error(static_cast<int>(::GetLastError()), std::system_category(), what);
	}
}

::HANDLE to_handle (std::intptr_t value) noexcept
{
	return reinterpret_cast<::HANDLE>(value);
}

std::intptr_t from_handle (::HANDLE handle) noexcept
{
	return reinterpret_cast<std::intptr_t>(handle);
}

struct pipe
{
	::HANDLE read = nullptr;
	::HANDLE write = nullptr;

	pipe ()
	{
		::SECURITY_ATTRIBUTES attributes{};
		attributes.nLength = sizeof(attributes);
		attributes.bInheritHandle = TRUE;
		require(::CreatePipe(&read, &write, &attributes, 0), "CreatePipe");
	}
};

std::FILE *open (::HANDLE end, int flags, const char *mode)
{
	const auto fd = ::_open_osfhandle(from_handle(end), flags);
	if (fd == -1)
	{
		::CloseHandle(end);
		throw std::system_error(errno, std::generic_category(), "_open_osfhandle");
	}
	auto *file = ::_fdopen(fd, mode);
	if (file == nullptr)
	{
		const auto error = errno;
		::_close(fd);
		throw std::system_error(error, std::generic_category(), "_fdopen");
	}
	return file;
}

} // namespace

process::process (const std::vector<std::string> &command, capture capture)
{
	const pipe input;
	::SetHandleInformation(input.write, HANDLE_FLAG_INHERIT, 0);
	input_.reset(open(input.write, _O_WRONLY | _O_TEXT, "w"));
	const pipe output;
	::SetHandleInformation(output.read, HANDLE_FLAG_INHERIT, 0);
	output_.reset(open(output.read, _O_RDONLY | _O_TEXT, "r"));

	std::string line;
	for (const auto &arg: command)
	{
		line += '"' + arg + "\" ";
	}

	::STARTUPINFOA startup{};
	startup.cb = sizeof(startup);
	startup.dwFlags = STARTF_USESTDHANDLES;
	startup.hStdInput = input.read;
	startup.hStdOutput = output.write;
	startup.hStdError = capture == capture::output_and_error ? output.write : ::GetStdHandle(STD_ERROR_HANDLE);
	::PROCESS_INFORMATION info{};
	const auto started = ::CreateProcessA(
		command.front().c_str(),
		line.data(),
		nullptr,
		nullptr,
		TRUE,
		0,
		nullptr,
		nullptr,
		&startup,
		&info
	);
	const auto error = ::GetLastError();

	::CloseHandle(input.read);
	::CloseHandle(output.write);
	if (!started)
	{
		throw std::system_error(static_cast<int>(error), std::system_category(), command.front());
	}
	::CloseHandle(info.hThread);
	child_ = from_handle(info.hProcess);
}

process::~process ()
{
	::CloseHandle(to_handle(child_));
}

int process::wait () const
{
	::DWORD code = 0;
	require(::WaitForSingleObject(to_handle(child_), INFINITE) == WAIT_OBJECT_0, "WaitForSingleObject");
	require(::GetExitCodeProcess(to_handle(child_), &code), "GetExitCodeProcess");
	return static_cast<int>(code);
}

void process::kill () const noexcept
{
	::TerminateProcess(to_handle(child_), 1);
}

} // namespace turner::app_server_e2e

#endif // __pal_os_windows
