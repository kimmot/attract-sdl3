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

#include "fe_stats_db.hpp"
#include "fe_base.hpp"
#include "fe_info.hpp"

#include <sqlite3.h>
#include <ctime>

namespace
{
	const char *INIT_PRAGMAS_SQL =
		"PRAGMA journal_mode = WAL;"
		"PRAGMA synchronous = NORMAL;"
		"PRAGMA foreign_keys = ON;";

	const char *INIT_SCHEMA_SQL =
		"CREATE TABLE IF NOT EXISTS games ("
		"    id          INTEGER PRIMARY KEY AUTOINCREMENT,"
		"    primary_key TEXT UNIQUE NOT NULL,"
		"    created_at  INTEGER NOT NULL"
		");"
		"CREATE TABLE IF NOT EXISTS game_aliases ("
		"    alias_key   TEXT PRIMARY KEY,"
		"    game_id     INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
		"    created_at  INTEGER NOT NULL"
		");"
		"CREATE INDEX IF NOT EXISTS idx_aliases_game_id ON game_aliases(game_id);"
		"CREATE TABLE IF NOT EXISTS events ("
		"    id          INTEGER PRIMARY KEY AUTOINCREMENT,"
		"    ts          INTEGER NOT NULL,"
		"    game_id     INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
		"    display     TEXT,"
		"    filter      TEXT,"
		"    event_type  TEXT NOT NULL,"
		"    duration    INTEGER DEFAULT 0,"
		"    exit_code   INTEGER DEFAULT 0"
		");"
		"CREATE INDEX IF NOT EXISTS idx_events_game_id ON events(game_id);"
		"CREATE INDEX IF NOT EXISTS idx_events_ts ON events(ts);";
}

FeStatsDB::FeStatsDB()
	: m_db( nullptr ),
	m_stmt_find_alias( nullptr ),
	m_stmt_insert_game( nullptr ),
	m_stmt_insert_alias( nullptr ),
	m_stmt_insert_event( nullptr )
{
}

FeStatsDB::~FeStatsDB()
{
	close();
}

bool FeStatsDB::exec_sql( const char *sql )
{
	char *err_msg = nullptr;
	int rc = sqlite3_exec( m_db, sql, nullptr, nullptr, &err_msg );
	if ( rc != SQLITE_OK )
	{
		FeLog() << "SQLite error: " << ( err_msg ? err_msg : sqlite3_errstr( rc ) ) << std::endl;
		sqlite3_free( err_msg );
		return false;
	}
	return true;
}

bool FeStatsDB::prepare_statements()
{
	const char *find_sql = "SELECT game_id FROM game_aliases WHERE alias_key = ?1;";
	if ( sqlite3_prepare_v2( m_db, find_sql, -1, &m_stmt_find_alias, nullptr ) != SQLITE_OK )
	{
		FeLog() << "Failed to prepare find_alias statement: " << sqlite3_errmsg( m_db ) << std::endl;
		return false;
	}

	const char *ins_game_sql = "INSERT INTO games (primary_key, created_at) VALUES (?1, ?2);";
	if ( sqlite3_prepare_v2( m_db, ins_game_sql, -1, &m_stmt_insert_game, nullptr ) != SQLITE_OK )
	{
		FeLog() << "Failed to prepare insert_game statement: " << sqlite3_errmsg( m_db ) << std::endl;
		return false;
	}

	const char *ins_alias_sql = "INSERT INTO game_aliases (alias_key, game_id, created_at) VALUES (?1, ?2, ?3);";
	if ( sqlite3_prepare_v2( m_db, ins_alias_sql, -1, &m_stmt_insert_alias, nullptr ) != SQLITE_OK )
	{
		FeLog() << "Failed to prepare insert_alias statement: " << sqlite3_errmsg( m_db ) << std::endl;
		return false;
	}

	const char *ins_event_sql =
		"INSERT INTO events (ts, game_id, display, filter, event_type, duration, exit_code) "
		"VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7);";
	if ( sqlite3_prepare_v2( m_db, ins_event_sql, -1, &m_stmt_insert_event, nullptr ) != SQLITE_OK )
	{
		FeLog() << "Failed to prepare insert_event statement: " << sqlite3_errmsg( m_db ) << std::endl;
		return false;
	}

	return true;
}

void FeStatsDB::finalize_statements()
{
	if ( m_stmt_find_alias )
	{
		sqlite3_finalize( m_stmt_find_alias );
		m_stmt_find_alias = nullptr;
	}
	if ( m_stmt_insert_game )
	{
		sqlite3_finalize( m_stmt_insert_game );
		m_stmt_insert_game = nullptr;
	}
	if ( m_stmt_insert_alias )
	{
		sqlite3_finalize( m_stmt_insert_alias );
		m_stmt_insert_alias = nullptr;
	}
	if ( m_stmt_insert_event )
	{
		sqlite3_finalize( m_stmt_insert_event );
		m_stmt_insert_event = nullptr;
	}
}

bool FeStatsDB::migrate_schema()
{
	sqlite3_stmt *stmt = nullptr;
	if ( sqlite3_prepare_v2( m_db, "PRAGMA table_info(events);", -1, &stmt, nullptr ) != SQLITE_OK )
	{
		FeLog() << "Failed to inspect events table schema: " << sqlite3_errmsg( m_db ) << std::endl;
		return false;
	}

	bool has_filter = false;
	while ( sqlite3_step( stmt ) == SQLITE_ROW )
	{
		const unsigned char *col_name = sqlite3_column_text( stmt, 1 );
		if ( col_name && std::string( reinterpret_cast<const char *>( col_name ) ) == "filter" )
		{
			has_filter = true;
			break;
		}
	}
	sqlite3_finalize( stmt );

	if ( !has_filter )
	{
		FeDebug() << "Migrating stats database: adding 'filter' column to events table" << std::endl;
		if ( !exec_sql( "ALTER TABLE events ADD COLUMN filter TEXT;" ) )
			return false;
	}

	return true;
}

bool FeStatsDB::init( const std::string &db_path )
{
	close();

	int rc = sqlite3_open_v2(
		db_path.c_str(),
		&m_db,
		SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
		nullptr );

	if ( rc != SQLITE_OK )
	{
		FeLog() << "Error opening stats database '" << db_path << "': "
			<< ( m_db ? sqlite3_errmsg( m_db ) : sqlite3_errstr( rc ) ) << std::endl;
		close();
		return false;
	}

	// Wait briefly if another process holds a lock
	sqlite3_busy_timeout( m_db, 1000 );

	if ( !exec_sql( INIT_PRAGMAS_SQL )
		|| !exec_sql( INIT_SCHEMA_SQL )
		|| !migrate_schema()
		|| !prepare_statements() )
	{
		close();
		return false;
	}

	FeDebug() << "Stats database initialized: " << db_path << std::endl;
	return true;
}

void FeStatsDB::close()
{
	finalize_statements();

	if ( m_db )
	{
		sqlite3_close( m_db );
		m_db = nullptr;
	}
}

int64_t FeStatsDB::resolve_game_id( const std::string &alias_key )
{
	if ( !m_db || alias_key.empty() )
		return -1;

	sqlite3_reset( m_stmt_find_alias );
	sqlite3_clear_bindings( m_stmt_find_alias );
	sqlite3_bind_text( m_stmt_find_alias, 1, alias_key.c_str(), static_cast<int>( alias_key.size() ), SQLITE_TRANSIENT );

	int rc = sqlite3_step( m_stmt_find_alias );
	if ( rc == SQLITE_ROW )
	{
		int64_t game_id = sqlite3_column_int64( m_stmt_find_alias, 0 );
		sqlite3_reset( m_stmt_find_alias );
		return game_id;
	}
	sqlite3_reset( m_stmt_find_alias );

	if ( rc != SQLITE_DONE )
	{
		FeLog() << "Error querying game alias '" << alias_key << "': " << sqlite3_errmsg( m_db ) << std::endl;
		return -1;
	}

	// Not found: insert new game and alias within a transaction
	if ( !exec_sql( "BEGIN IMMEDIATE;" ) )
		return -1;

	int64_t now = static_cast<int64_t>( std::time( nullptr ) );
	int64_t new_game_id = -1;

	sqlite3_reset( m_stmt_insert_game );
	sqlite3_clear_bindings( m_stmt_insert_game );
	sqlite3_bind_text( m_stmt_insert_game, 1, alias_key.c_str(), static_cast<int>( alias_key.size() ), SQLITE_TRANSIENT );
	sqlite3_bind_int64( m_stmt_insert_game, 2, now );

	rc = sqlite3_step( m_stmt_insert_game );
	sqlite3_reset( m_stmt_insert_game );

	if ( rc != SQLITE_DONE )
	{
		FeLog() << "Error inserting game '" << alias_key << "': " << sqlite3_errmsg( m_db ) << std::endl;
		exec_sql( "ROLLBACK;" );
		return -1;
	}

	new_game_id = sqlite3_last_insert_rowid( m_db );

	sqlite3_reset( m_stmt_insert_alias );
	sqlite3_clear_bindings( m_stmt_insert_alias );
	sqlite3_bind_text( m_stmt_insert_alias, 1, alias_key.c_str(), static_cast<int>( alias_key.size() ), SQLITE_TRANSIENT );
	sqlite3_bind_int64( m_stmt_insert_alias, 2, new_game_id );
	sqlite3_bind_int64( m_stmt_insert_alias, 3, now );

	rc = sqlite3_step( m_stmt_insert_alias );
	sqlite3_reset( m_stmt_insert_alias );

	if ( rc != SQLITE_DONE )
	{
		FeLog() << "Error inserting game alias '" << alias_key << "': " << sqlite3_errmsg( m_db ) << std::endl;
		exec_sql( "ROLLBACK;" );
		return -1;
	}

	if ( !exec_sql( "COMMIT;" ) )
	{
		exec_sql( "ROLLBACK;" );
		return -1;
	}

	return new_game_id;
}

void FeStatsDB::log_event( int64_t game_id,
	const std::string &display,
	const std::string &filter,
	const std::string &event_type,
	int duration,
	int exit_code )
{
	if ( !m_db || game_id <= 0 )
		return;

	int64_t now = static_cast<int64_t>( std::time( nullptr ) );

	sqlite3_reset( m_stmt_insert_event );
	sqlite3_clear_bindings( m_stmt_insert_event );
	sqlite3_bind_int64( m_stmt_insert_event, 1, now );
	sqlite3_bind_int64( m_stmt_insert_event, 2, game_id );
	sqlite3_bind_text( m_stmt_insert_event, 3, display.c_str(), static_cast<int>( display.size() ), SQLITE_TRANSIENT );
	sqlite3_bind_text( m_stmt_insert_event, 4, filter.c_str(), static_cast<int>( filter.size() ), SQLITE_TRANSIENT );
	sqlite3_bind_text( m_stmt_insert_event, 5, event_type.c_str(), static_cast<int>( event_type.size() ), SQLITE_TRANSIENT );
	sqlite3_bind_int( m_stmt_insert_event, 6, duration );
	sqlite3_bind_int( m_stmt_insert_event, 7, exit_code );

	int rc = sqlite3_step( m_stmt_insert_event );
	sqlite3_reset( m_stmt_insert_event );

	if ( rc != SQLITE_DONE )
	{
		FeLog() << "Error logging stats event '" << event_type << "': " << sqlite3_errmsg( m_db ) << std::endl;
	}
}

std::string FeStatsDB::make_alias_key( const FeRomInfo &rom,
	const FeEmulatorInfo *emu )
{
	const std::string &romname = rom.get_info( FeRomInfo::Romname );
	const std::string &emulator = rom.get_info( FeRomInfo::Emulator );

	if ( emu )
	{
		switch ( emu->get_info_source() )
		{
		case FeEmulatorInfo::Steam:
			return "steam:" + romname;

		case FeEmulatorInfo::Listsoftware:
		case FeEmulatorInfo::Listsoftware_tgdb:
		{
			std::string sys;
			const std::vector<std::string> &systems = emu->get_systems();
			if ( !systems.empty() )
				sys = systems.front();
			if ( sys.empty() )
				sys = emulator;

			return "swlist:" + sys + ":" + romname;
		}

		default:
			break;
		}
	}

	return emulator + ":" + romname;
}
