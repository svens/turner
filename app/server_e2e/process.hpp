#pragma once

/**
 * \file app/server_e2e/process.hpp
 * Child process
 */

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace turner::app_server_e2e
{

/// Child process with standard input and output connected to this one. Its functions block without time limit and throw
/// \c std::system_error on failure.
class process
{
public:

	/// What read_line() returns lines of
	enum class capture
	{
		/// Standard output
		output,

		/// Standard output and standard error
		output_and_error,
	};

	/// Start \a command: path of the executable and its arguments, on Windows none of them containing \c '"'
	explicit process (const std::vector<std::string> &command, capture capture = capture::output);

	/// Close pipes. The child is not waited for.
	~process ();

	process (const process &) = delete;
	process &operator= (const process &) = delete;

	/// Return next captured line of the child, without line end. Throws \c std::runtime_error at its end.
	[[nodiscard]] std::string read_line () const;

	/// Close the child's standard input
	void close_input () noexcept;

	/// Wait until the child exits and return its exit code, or on POSIX negative number of the signal that ended it
	[[nodiscard]] int wait () const;

	/// Send signal \a number to the child. POSIX only.
	void signal (int number) const;

	/// End the child forcibly; callable from any thread before wait() returns
	void kill () const noexcept;

private:

	struct file_close
	{
		void operator() (std::FILE *file) const noexcept
		{
			std::ignore = std::fclose(file);
		}
	};

	using file_ptr = std::unique_ptr<std::FILE, file_close>;

	std::intptr_t child_ = 0;
	file_ptr input_{};
	file_ptr output_{};
};

} // namespace turner::app_server_e2e
