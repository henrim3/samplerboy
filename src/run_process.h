#pragma once

#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
extern char ** environ;
#endif

inline bool run_process( const std::vector<std::string> & arguments ) {
  if ( arguments.empty() )
    return false;
#ifdef _WIN32
  std::string command;
  for ( const auto & argument : arguments ) {
    if ( !command.empty() )
      command += ' ';
    command += '"';
    size_t slashes = 0;
    for ( char c : argument ) {
      if ( c == '\\' ) {
        ++slashes;
      } else if ( c == '"' ) {
        command.append( slashes * 2 + 1, '\\' );
        command += c;
        slashes = 0;
      } else {
        command.append( slashes, '\\' );
        command += c;
        slashes = 0;
      }
    }
    command.append( slashes * 2, '\\' );
    command += '"';
  }
  STARTUPINFOA startup{};
  startup.cb = sizeof( startup );
  PROCESS_INFORMATION process{};
  if ( !CreateProcessA( nullptr, command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                        &process ) )
    return false;
  WaitForSingleObject( process.hProcess, INFINITE );
  DWORD status = 1;
  GetExitCodeProcess( process.hProcess, &status );
  CloseHandle( process.hThread );
  CloseHandle( process.hProcess );
  return status == 0;
#else
  std::vector<char *> argv;
  argv.reserve( arguments.size() + 1 );
  for ( const auto & argument : arguments )
    argv.push_back( const_cast<char *>( argument.c_str() ) );
  argv.push_back( nullptr );
  pid_t child;
  if ( posix_spawnp( &child, argv[0], nullptr, nullptr, argv.data(), environ ) )
    return false;
  int status = 0;
  pid_t waited;
  do {
    waited = waitpid( child, &status, 0 );
  } while ( waited < 0 && errno == EINTR );
  if ( waited < 0 )
    return false;
  return WIFEXITED( status ) && WEXITSTATUS( status ) == 0;
#endif
}
