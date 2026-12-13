/*
 *
 *  Attract-Mode frontend
 *  Copyright (C) 2026 Attract-Mode contributors
 *
 *  This file is part of Attract-Mode.
 *
 *  Attract-Mode is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  Attract-Mode is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with Attract-Mode.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef FE_STATS_DB_HPP
#define FE_STATS_DB_HPP

#include <cstdint>
#include <string>

struct sqlite3;
struct sqlite3_stmt;
class FeRomInfo;
class FeEmulatorInfo;

class FeStatsDB
{
public:
	FeStatsDB();
	~FeStatsDB();

	FeStatsDB( const FeStatsDB & ) = delete;
	FeStatsDB &operator=( const FeStatsDB & ) = delete;

	bool init( const std::string &db_path );
	void close();

	bool is_open() const { return m_db != nullptr; }

	int64_t resolve_game_id( const std::string &alias_key );
	void log_event( int64_t game_id,
		const std::string &display,
		const std::string &filter,
		const std::string &event_type,
		int duration = 0,
		int exit_code = 0 );

	static std::string make_alias_key( const FeRomInfo &rom,
		const FeEmulatorInfo *emu );

private:
	bool exec_sql( const char *sql );
	bool migrate_schema();
	bool prepare_statements();
	void finalize_statements();

	sqlite3 *m_db;
	sqlite3_stmt *m_stmt_find_alias;
	sqlite3_stmt *m_stmt_insert_game;
	sqlite3_stmt *m_stmt_insert_alias;
	sqlite3_stmt *m_stmt_insert_event;
};

#endif
