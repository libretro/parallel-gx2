// The emulated portals' engines as they were in C++ (Infinity.cpp,
// Dimensions.cpp and Skylander.cpp before portal_*.c), their bodies as they
// were, over oracle_shim.h's stand-ins: what the C units are checked against.
#include "oracle_shim.h"

namespace oracle
{
	// ---- Infinity.h
	constexpr uint16 INF_BLOCK_COUNT = 0x14;
	constexpr uint16 INF_BLOCK_SIZE = 0x10;
	constexpr uint16 INF_FIGURE_SIZE = INF_BLOCK_COUNT * INF_BLOCK_SIZE;
	constexpr uint8 MAX_FIGURES = 9;
	// The emulated base. Commands run one at a time on whichever transfer
	// worker hid_portal hands them to, so the state below is the runner's
	// alone; each answer is queued for an interrupt read, which waits for one.
	// No figure is placed on it in this core.
	class InfinityUSB {
	  public:
		struct InfinityFigure final
		{
			std::array<uint8, INF_FIGURE_SIZE> data{};
			bool present = false;
			uint8 orderAdded = 255;
		};

		// for each title, before its transfers start
		void Start();
		// wakes the reads still waiting, before the transfer workers stop
		void Close();
		// once they have
		void Stop();

		void Submit(const uint8* buf, uint32 length);
		// false once closed
		bool GetStatus(std::array<uint8, 32>& response);

	  public:
		static void RunCommand(void* ctx, const unsigned char* cmd, unsigned len);
		void SendCommand(uint8* buf, uint32 length);
		void GetBlankResponse(uint8 sequence, std::array<uint8, 32>& replyBuf);
		void DescrambleAndSeed(uint8* buf, uint8 sequence,
							   std::array<uint8, 32>& replyBuf);
		void GetNextAndScramble(uint8 sequence, std::array<uint8, 32>& replyBuf);
		void GetPresentFigures(uint8 sequence, std::array<uint8, 32>& replyBuf);
		void QueryBlock(uint8 figNum, uint8 block, std::array<uint8, 32>& replyBuf,
						uint8 sequence);
		void WriteBlock(uint8 figNum, uint8 block, const uint8* toWriteBuf,
						std::array<uint8, 32>& replyBuf, uint8 sequence);
		void GetFigureIdentifier(uint8 figNum, uint8 sequence,
								 std::array<uint8, 32>& replyBuf);
		uint8 GenerateChecksum(const std::array<uint8, 32>& data,
							   int numOfBytes) const;
		uint32 Descramble(uint64 numToDescramble);
		uint64 Scramble(uint32 numToScramble, uint32 garbage);
		void GenerateSeed(uint32 seed);
		uint32 GetNext();
		InfinityFigure& GetFigureByOrder(uint8 orderAdded);

		hid_portal_t m_portal;
		bool m_started = false;
		std::array<InfinityFigure, MAX_FIGURES> m_figures;
		uint32 m_randomA = 0;
		uint32 m_randomB = 0;
		uint32 m_randomC = 0;
		uint32 m_randomD = 0;
	};

	// ---- Infinity.cpp
	void InfinityUSB::Start()
	{
		// a title loaded again without its unload in between
		Stop();
		for (auto& f : m_figures)
			f = {};
		m_randomA = m_randomB = m_randomC = m_randomD = 0;
		m_started = hid_portal_init(&m_portal, &InfinityUSB::RunCommand, this);
	}

	void InfinityUSB::Close()
	{
		if (m_started)
			hid_portal_close(&m_portal);
	}

	void InfinityUSB::Stop()
	{
		if (m_started)
			hid_portal_free(&m_portal);
		m_started = false;
	}

	void InfinityUSB::Submit(const uint8* buf, uint32 length)
	{
		if (m_started && !hid_portal_submit(&m_portal, buf, length))
			cemuLog_logDebug(LogType::Force, "Infinity base: command dropped, {} queued", HID_PORTAL_SLOTS);
	}

	void InfinityUSB::RunCommand(void* ctx, const unsigned char* cmd, unsigned len)
	{
		uint8 buf[HID_PORTAL_REPORT] = {};
		memcpy(buf, cmd, len);
		static_cast<InfinityUSB*>(ctx)->SendCommand(buf, len);
	}

	// the base answers an interrupt read only once it has something to say
	bool InfinityUSB::GetStatus(std::array<uint8, 32>& response)
	{
		uint8 report[HID_PORTAL_REPORT];
		if (!m_started || !hid_portal_read(&m_portal, report))
			return false;
		memcpy(response.data(), report, response.size());
		return true;
	}

	void InfinityUSB::SendCommand(uint8* buf, uint32 length)
	{
		const uint8 command = buf[2];
		const uint8 sequence = buf[3];

		std::array<uint8, 32> q_result{};

		switch (command)
		{
		case 0x80:
		{
			q_result = {0xaa, 0x15, 0x00, 0x00, 0x0f, 0x01, 0x00, 0x03,
						0x02, 0x09, 0x09, 0x43, 0x20, 0x32, 0x62, 0x36,
						0x36, 0x4b, 0x34, 0x99, 0x67, 0x31, 0x93, 0x8c};
			break;
		}
		case 0x81:
		{
			// Initiate Challenge
			DescrambleAndSeed(buf, sequence, q_result);
			break;
		}
		case 0x83:
		{
			// Challenge Response
			GetNextAndScramble(sequence, q_result);
			break;
		}
		case 0x90:
		case 0x92:
		case 0x93:
		case 0x95:
		case 0x96:
		{
			// Color commands
			GetBlankResponse(sequence, q_result);
			break;
		}
		case 0xA1:
		{
			// Get Present Figures
			GetPresentFigures(sequence, q_result);
			break;
		}
		case 0xA2:
		{
			// Read Block from Figure
			QueryBlock(buf[4], buf[5], q_result, sequence);
			break;
		}
		case 0xA3:
		{
			// Write block to figure
			WriteBlock(buf[4], buf[5], &buf[7], q_result, sequence);
			break;
		}
		case 0xB4:
		{
			// Get figure ID
			GetFigureIdentifier(buf[4], sequence, q_result);
			break;
		}
		case 0xB5:
		{
			// Get status?
			GetBlankResponse(sequence, q_result);
			break;
		}
		default:
			cemuLog_logDebug(LogType::Force, "Infinity base: unknown command {:02x}", command);
			break;
		}

		uint8 report[HID_PORTAL_REPORT] = {};
		memcpy(report, q_result.data(), q_result.size());
		hid_portal_report(&m_portal, report);
	}

	uint8 InfinityUSB::GenerateChecksum(const std::array<uint8, 32>& data,
										int numOfBytes) const
	{
		int checksum = 0;
		for (int i = 0; i < numOfBytes; i++)
		{
			checksum += data[i];
		}
		return (checksum & 0xFF);
	}

	void InfinityUSB::GetBlankResponse(uint8 sequence,
									   std::array<uint8, 32>& replyBuf)
	{
		replyBuf[0] = 0xaa;
		replyBuf[1] = 0x01;
		replyBuf[2] = sequence;
		replyBuf[3] = GenerateChecksum(replyBuf, 3);
	}

	void InfinityUSB::DescrambleAndSeed(uint8* buf, uint8 sequence,
										std::array<uint8, 32>& replyBuf)
	{
		uint64 value = uint64(buf[4]) << 56 | uint64(buf[5]) << 48 |
					   uint64(buf[6]) << 40 | uint64(buf[7]) << 32 |
					   uint64(buf[8]) << 24 | uint64(buf[9]) << 16 |
					   uint64(buf[10]) << 8 | uint64(buf[11]);
		uint32 seed = Descramble(value);
		GenerateSeed(seed);
		GetBlankResponse(sequence, replyBuf);
	}

	void InfinityUSB::GetNextAndScramble(uint8 sequence,
										 std::array<uint8, 32>& replyBuf)
	{
		const uint32 nextRandom = GetNext();
		const uint64 scrambledNextRandom = Scramble(nextRandom, 0);
		replyBuf = {0xAA, 0x09, sequence};
		replyBuf[3] = uint8((scrambledNextRandom >> 56) & 0xFF);
		replyBuf[4] = uint8((scrambledNextRandom >> 48) & 0xFF);
		replyBuf[5] = uint8((scrambledNextRandom >> 40) & 0xFF);
		replyBuf[6] = uint8((scrambledNextRandom >> 32) & 0xFF);
		replyBuf[7] = uint8((scrambledNextRandom >> 24) & 0xFF);
		replyBuf[8] = uint8((scrambledNextRandom >> 16) & 0xFF);
		replyBuf[9] = uint8((scrambledNextRandom >> 8) & 0xFF);
		replyBuf[10] = uint8(scrambledNextRandom & 0xFF);
		replyBuf[11] = GenerateChecksum(replyBuf, 11);
	}

	uint32 InfinityUSB::Descramble(uint64 numToDescramble)
	{
		uint64 mask = 0x8E55AA1B3999E8AA;
		uint32 ret = 0;

		for (int i = 0; i < 64; i++)
		{
			if (mask & 0x8000000000000000)
			{
				ret = (ret << 1) | (numToDescramble & 0x01);
			}

			numToDescramble >>= 1;
			mask <<= 1;
		}

		return ret;
	}

	uint64 InfinityUSB::Scramble(uint32 numToScramble, uint32 garbage)
	{
		uint64 mask = 0x8E55AA1B3999E8AA;
		uint64 ret = 0;

		for (int i = 0; i < 64; i++)
		{
			ret <<= 1;

			if ((mask & 1) != 0)
			{
				ret |= (numToScramble & 1);
				numToScramble >>= 1;
			}
			else
			{
				ret |= (garbage & 1);
				garbage >>= 1;
			}

			mask >>= 1;
		}

		return ret;
	}

	void InfinityUSB::GenerateSeed(uint32 seed)
	{
		m_randomA = 0xF1EA5EED;
		m_randomB = seed;
		m_randomC = seed;
		m_randomD = seed;

		for (int i = 0; i < 23; i++)
		{
			GetNext();
		}
	}

	uint32 InfinityUSB::GetNext()
	{
		uint32 a = m_randomA;
		uint32 b = m_randomB;
		uint32 c = m_randomC;
		uint32 ret = std::rotl(m_randomB, 27);

		const uint32 temp = (a + ((ret ^ 0xFFFFFFFF) + 1));
		b ^= std::rotl(c, 17);
		a = m_randomD;
		c += a;
		ret = b + temp;
		a += temp;

		m_randomC = a;
		m_randomA = b;
		m_randomB = c;
		m_randomD = ret;

		return ret;
	}

	void InfinityUSB::GetPresentFigures(uint8 sequence,
										std::array<uint8, 32>& replyBuf)
	{
		int x = 3;
		for (uint8 i = 0; i < m_figures.size(); i++)
		{
			uint8 slot = i == 0 ? 0x10 : (i < 4) ? 0x20
												 : 0x30;
			if (m_figures[i].present)
			{
				replyBuf[x] = slot + m_figures[i].orderAdded;
				replyBuf[x + 1] = 0x09;
				x += 2;
			}
		}
		replyBuf[0] = 0xaa;
		replyBuf[1] = x - 2;
		replyBuf[2] = sequence;
		replyBuf[x] = GenerateChecksum(replyBuf, x);
	}

	InfinityUSB::InfinityFigure&
	InfinityUSB::GetFigureByOrder(uint8 orderAdded)
	{
		for (uint8 i = 0; i < m_figures.size(); i++)
		{
			if (m_figures[i].orderAdded == orderAdded)
			{
				return m_figures[i];
			}
		}
		return m_figures[0];
	}

	void InfinityUSB::QueryBlock(uint8 fig_num, uint8 block,
								 std::array<uint8, 32>& replyBuf,
								 uint8 sequence)
	{
		InfinityFigure& figure = GetFigureByOrder(fig_num);

		replyBuf[0] = 0xaa;
		replyBuf[1] = 0x12;
		replyBuf[2] = sequence;
		replyBuf[3] = 0x00;
		const uint8 file_block = (block == 0) ? 1 : (block * 4);
		if (figure.present && file_block < 20)
		{
			memcpy(&replyBuf[4], figure.data.data() + (16 * file_block), 16);
		}
		replyBuf[20] = GenerateChecksum(replyBuf, 20);
	}

	void InfinityUSB::WriteBlock(uint8 fig_num, uint8 block,
								 const uint8* to_write_buf,
								 std::array<uint8, 32>& replyBuf,
								 uint8 sequence)
	{
		InfinityFigure& figure = GetFigureByOrder(fig_num);

		replyBuf[0] = 0xaa;
		replyBuf[1] = 0x02;
		replyBuf[2] = sequence;
		replyBuf[3] = 0x00;
		const uint8 file_block = (block == 0) ? 1 : (block * 4);
		if (figure.present && file_block < 20)
		{
			memcpy(figure.data.data() + (file_block * 16), to_write_buf, 16);
		}
		replyBuf[4] = GenerateChecksum(replyBuf, 4);
	}

	void InfinityUSB::GetFigureIdentifier(uint8 fig_num, uint8 sequence,
										  std::array<uint8, 32>& replyBuf)
	{
		InfinityFigure& figure = GetFigureByOrder(fig_num);

		replyBuf[0] = 0xaa;
		replyBuf[1] = 0x09;
		replyBuf[2] = sequence;
		replyBuf[3] = 0x00;

		if (figure.present)
		{
			memcpy(&replyBuf[4], figure.data.data(), 7);
		}
		replyBuf[11] = GenerateChecksum(replyBuf, 11);
	}

	// ---- Dimensions.h
	static constexpr std::array<uint8, 16> COMMAND_KEY = {0x55, 0xFE, 0xF6, 0xB0, 0x62, 0xBF, 0x0B, 0x41,
														  0xC9, 0xB3, 0x7C, 0xB4, 0x97, 0x3E, 0x29, 0x7B};
	class DimensionsUSB
	{
	  public:
		struct DimensionsMini final
		{
			std::array<uint8, 0x2D * 0x04> data{};
			uint8 index = 255;
			uint8 pad = 255;
			uint32 id = 0;
		};

		// for each title, before its transfers start
		void Start();
		// wakes the reads still waiting, before the transfer workers stop
		void Close();
		// once they have
		void Stop();

		void Submit(const uint8* buf, uint32 length);
		// false once closed
		bool GetStatus(std::array<uint8, 32>& response);

	  public:
		static void RunCommand(void* ctx, const unsigned char* cmd, unsigned len);
		void SendCommand(std::span<const uint8, 32> buf);
		void GenerateRandomNumber(std::span<const uint8, 8> buf, uint8 sequence,
								  std::array<uint8, 32>& replyBuf);
		void InitializeRNG(uint32 seed);
		void GetChallengeResponse(std::span<const uint8, 8> buf, uint8 sequence,
								  std::array<uint8, 32>& replyBuf);
		void QueryBlock(uint8 index, uint8 page, std::array<uint8, 32>& replyBuf,
						uint8 sequence);
		void WriteBlock(uint8 index, uint8 page, std::span<const uint8, 4> toWriteBuf, std::array<uint8, 32>& replyBuf,
						uint8 sequence);
		void GetModel(std::span<const uint8, 8> buf, uint8 sequence,
					  std::array<uint8, 32>& replyBuf);
		uint8 GenerateChecksum(const std::array<uint8, 32>& data,
							   int numOfBytes) const;
		std::array<uint8, 8> Decrypt(std::span<const uint8, 8> buf, std::optional<std::array<uint8, 16>> key);
		std::array<uint8, 8> Encrypt(std::span<const uint8, 8> buf, std::optional<std::array<uint8, 16>> key);
		uint32 GetNext();
		DimensionsMini& GetFigureByIndex(uint8 index);

		hid_portal_t m_portal;
		bool m_started = false;
		std::array<DimensionsMini, 7> m_figures{};
		uint32 m_randomA = 0;
		uint32 m_randomB = 0;
		uint32 m_randomC = 0;
		uint32 m_randomD = 0;
	};

	// ---- Dimensions.cpp
	void DimensionsUSB::Start()
	{
		// a title loaded again without its unload in between
		Stop();
		for (auto& f : m_figures)
			f = {};
		m_randomA = m_randomB = m_randomC = m_randomD = 0;
		m_started = hid_portal_init(&m_portal, &DimensionsUSB::RunCommand, this);
	}

	void DimensionsUSB::Close()
	{
		if (m_started)
			hid_portal_close(&m_portal);
	}

	void DimensionsUSB::Stop()
	{
		if (m_started)
			hid_portal_free(&m_portal);
		m_started = false;
	}

	void DimensionsUSB::Submit(const uint8* buf, uint32 length)
	{
		if (m_started && !hid_portal_submit(&m_portal, buf, length))
			cemuLog_logDebug(LogType::Force, "Dimensions toypad: command dropped, {} queued", HID_PORTAL_SLOTS);
	}

	void DimensionsUSB::RunCommand(void* ctx, const unsigned char* cmd, unsigned len)
	{
		std::array<uint8, 32> buf = {};
		memcpy(buf.data(), cmd, std::min<unsigned>(len, 32));
		static_cast<DimensionsUSB*>(ctx)->SendCommand(buf);
	}

	// the toypad answers an interrupt read only once it has something to say
	bool DimensionsUSB::GetStatus(std::array<uint8, 32>& response)
	{
		uint8 report[HID_PORTAL_REPORT];
		if (!m_started || !hid_portal_read(&m_portal, report))
			return false;
		memcpy(response.data(), report, response.size());
		return true;
	}

	void DimensionsUSB::SendCommand(std::span<const uint8, 32> buf)
	{
		const uint8 command = buf[2];
		const uint8 sequence = buf[3];

		std::array<uint8, 32> q_result{};

		switch (command)
		{
		case 0xB0: // Wake
		{
			// Consistent device response to the wake command
			q_result = {0x55, 0x0e, 0x01, 0x28, 0x63, 0x29,
						0x20, 0x4c, 0x45, 0x47, 0x4f, 0x20,
						0x32, 0x30, 0x31, 0x34, 0x46};
			break;
		}
		case 0xB1: // Seed
		{
			// Initialise a random number generator using the seed provided
			GenerateRandomNumber(std::span<const uint8, 8>{buf.begin() + 4, 8}, sequence, q_result);
			break;
		}
		case 0xB3: // Challenge
		{
			// Get the next number in the sequence based on the RNG from 0xB1 command
			GetChallengeResponse(std::span<const uint8, 8>{buf.begin() + 4, 8}, sequence, q_result);
			break;
		}
		case 0xC0: // Color
		case 0xC1: // Get Pad Color
		case 0xC2: // Fade
		case 0xC3: // Flash
		case 0xC4: // Fade Random
		case 0xC6: // Fade All
		case 0xC7: // Flash All
		case 0xC8: // Color All
		{
			// Send a blank response to acknowledge color has been sent to toypad
			q_result = {0x55, 0x01, sequence};
			q_result[3] = GenerateChecksum(q_result, 3);
			break;
		}
		case 0xD2: // Read
		{
			// Read 4 pages from the figure at index (buf[4]), starting with page buf[5]
			QueryBlock(buf[4], buf[5], q_result, sequence);
			break;
		}
		case 0xD3: // Write
		{
			// Write 4 bytes to page buf[5] to the figure at index buf[4]
			WriteBlock(buf[4], buf[5], std::span<const uint8, 4>{buf.begin() + 6, 4}, q_result, sequence);
			break;
		}
		case 0xD4: // Model
		{
			// Get the model id of the figure at index buf[4]
			GetModel(std::span<const uint8, 8>{buf.begin() + 4, 8}, sequence, q_result);
			break;
		}
		case 0xD0: // Tag List
		case 0xE1: // PWD
		case 0xE5: // Active
		case 0xFF: // LEDS Query
		{
			// Further investigation required
			cemuLog_log(LogType::Force, "Unimplemented LD Function: {:x}", command);
			break;
		}
		default:
		{
			cemuLog_log(LogType::Force, "Unknown LD Function: {:x}", command);
			break;
		}
		}

		uint8 report[HID_PORTAL_REPORT] = {};
		memcpy(report, q_result.data(), q_result.size());
		hid_portal_report(&m_portal, report);
	}

	void DimensionsUSB::GenerateRandomNumber(std::span<const uint8, 8> buf, uint8 sequence,
											 std::array<uint8, 32>& replyBuf)
	{
		// Decrypt payload into an 8 byte array
		std::array<uint8, 8> value = Decrypt(buf, std::nullopt);
		// Seed is the first 4 bytes (little endian) of the decrypted payload
		uint32 seed = (uint32&)value[0];
		// Confirmation is the second 4 bytes (big endian) of the decrypted payload
		uint32 conf = (uint32be&)value[4];
		// Initialize rng using the seed from decrypted payload
		InitializeRNG(seed);
		// Encrypt 8 bytes, first 4 bytes is the decrypted confirmation from payload, 2nd 4 bytes are blank
		std::array<uint8, 8> valueToEncrypt = {value[4], value[5], value[6], value[7], 0, 0, 0, 0};
		std::array<uint8, 8> encrypted = Encrypt(valueToEncrypt, std::nullopt);
		replyBuf[0] = 0x55;
		replyBuf[1] = 0x09;
		replyBuf[2] = sequence;
		// Copy encrypted value to response data
		memcpy(&replyBuf[3], encrypted.data(), encrypted.size());
		replyBuf[11] = GenerateChecksum(replyBuf, 11);
	}

	void DimensionsUSB::GetChallengeResponse(std::span<const uint8, 8> buf, uint8 sequence,
											 std::array<uint8, 32>& replyBuf)
	{
		// Decrypt payload into an 8 byte array
		std::array<uint8, 8> value = Decrypt(buf, std::nullopt);
		// Confirmation is the first 4 bytes of the decrypted payload
		uint32 conf = (uint32be&)value[0];
		// Generate next random number based on RNG
		uint32 nextRandom = GetNext();
		// Encrypt an 8 byte array, first 4 bytes are the next random number (little endian)
		// followed by the confirmation from the decrypted payload
		std::array<uint8, 8> valueToEncrypt = {uint8(nextRandom & 0xFF), uint8((nextRandom >> 8) & 0xFF),
											   uint8((nextRandom >> 16) & 0xFF), uint8((nextRandom >> 24) & 0xFF),
											   value[0], value[1], value[2], value[3]};
		std::array<uint8, 8> encrypted = Encrypt(valueToEncrypt, std::nullopt);
		replyBuf[0] = 0x55;
		replyBuf[1] = 0x09;
		replyBuf[2] = sequence;
		// Copy encrypted value to response data
		memcpy(&replyBuf[3], encrypted.data(), encrypted.size());
		replyBuf[11] = GenerateChecksum(replyBuf, 11);
	}

	void DimensionsUSB::InitializeRNG(uint32 seed)
	{
		m_randomA = 0xF1EA5EED;
		m_randomB = seed;
		m_randomC = seed;
		m_randomD = seed;

		for (int i = 0; i < 42; i++)
		{
			GetNext();
		}
	}

	uint32 DimensionsUSB::GetNext()
	{
		uint32 e = m_randomA - std::rotl(m_randomB, 21);
		m_randomA = m_randomB ^ std::rotl(m_randomC, 19);
		m_randomB = m_randomC + std::rotl(m_randomD, 6);
		m_randomC = m_randomD + e;
		m_randomD = e + m_randomA;
		return m_randomD;
	}

	std::array<uint8, 8> DimensionsUSB::Decrypt(std::span<const uint8, 8> buf, std::optional<std::array<uint8, 16>> key)
	{
		// Value to decrypt is separated in to two little endian 32 bit unsigned integers
		uint32 dataOne = (uint32&)buf[0];
		uint32 dataTwo = (uint32&)buf[4];

		// Use the key as 4 32 bit little endian unsigned integers
		uint32 keyOne;
		uint32 keyTwo;
		uint32 keyThree;
		uint32 keyFour;

		if (key)
		{
			keyOne = (uint32&)key.value()[0];
			keyTwo = (uint32&)key.value()[4];
			keyThree = (uint32&)key.value()[8];
			keyFour = (uint32&)key.value()[12];
		}
		else
		{
			keyOne = (uint32&)COMMAND_KEY[0];
			keyTwo = (uint32&)COMMAND_KEY[4];
			keyThree = (uint32&)COMMAND_KEY[8];
			keyFour = (uint32&)COMMAND_KEY[12];
		}

		uint32 sum = 0xC6EF3720;
		uint32 delta = 0x9E3779B9;

		for (int i = 0; i < 32; i++)
		{
			dataTwo -= (((dataOne << 4) + keyThree) ^ (dataOne + sum) ^ ((dataOne >> 5) + keyFour));
			dataOne -= (((dataTwo << 4) + keyOne) ^ (dataTwo + sum) ^ ((dataTwo >> 5) + keyTwo));
			sum -= delta;
		}

		cemu_assert(sum == 0);

		std::array<uint8, 8> decrypted = {uint8(dataOne & 0xFF), uint8((dataOne >> 8) & 0xFF),
										  uint8((dataOne >> 16) & 0xFF), uint8((dataOne >> 24) & 0xFF),
										  uint8(dataTwo & 0xFF), uint8((dataTwo >> 8) & 0xFF),
										  uint8((dataTwo >> 16) & 0xFF), uint8((dataTwo >> 24) & 0xFF)};
		return decrypted;
	}
	std::array<uint8, 8> DimensionsUSB::Encrypt(std::span<const uint8, 8> buf, std::optional<std::array<uint8, 16>> key)
	{
		// Value to encrypt is separated in to two little endian 32 bit unsigned integers
		uint32 dataOne = (uint32&)buf[0];
		uint32 dataTwo = (uint32&)buf[4];

		// Use the key as 4 32 bit little endian unsigned integers
		uint32 keyOne;
		uint32 keyTwo;
		uint32 keyThree;
		uint32 keyFour;

		if (key)
		{
			keyOne = (uint32&)key.value()[0];
			keyTwo = (uint32&)key.value()[4];
			keyThree = (uint32&)key.value()[8];
			keyFour = (uint32&)key.value()[12];
		}
		else
		{
			keyOne = (uint32&)COMMAND_KEY[0];
			keyTwo = (uint32&)COMMAND_KEY[4];
			keyThree = (uint32&)COMMAND_KEY[8];
			keyFour = (uint32&)COMMAND_KEY[12];
		}

		uint32 sum = 0;
		uint32 delta = 0x9E3779B9;

		for (int i = 0; i < 32; i++)
		{
			sum += delta;
			dataOne += (((dataTwo << 4) + keyOne) ^ (dataTwo + sum) ^ ((dataTwo >> 5) + keyTwo));
			dataTwo += (((dataOne << 4) + keyThree) ^ (dataOne + sum) ^ ((dataOne >> 5) + keyFour));
		}

		cemu_assert(sum == 0xC6EF3720);

		std::array<uint8, 8> encrypted = {uint8(dataOne & 0xFF), uint8((dataOne >> 8) & 0xFF),
										  uint8((dataOne >> 16) & 0xFF), uint8((dataOne >> 24) & 0xFF),
										  uint8(dataTwo & 0xFF), uint8((dataTwo >> 8) & 0xFF),
										  uint8((dataTwo >> 16) & 0xFF), uint8((dataTwo >> 24) & 0xFF)};
		return encrypted;
	}

	DimensionsUSB::DimensionsMini&
	DimensionsUSB::GetFigureByIndex(uint8 index)
	{
		return m_figures[index];
	}

	void DimensionsUSB::QueryBlock(uint8 index, uint8 page,
								   std::array<uint8, 32>& replyBuf,
								   uint8 sequence)
	{
		replyBuf[0] = 0x55;
		replyBuf[1] = 0x12;
		replyBuf[2] = sequence;
		replyBuf[3] = 0x00;

		// Index from game begins at 1 rather than 0, so minus 1 here
		if (const uint8 figureIndex = index - 1; figureIndex < 7)
		{
			const DimensionsMini& figure = GetFigureByIndex(figureIndex);

			// Query 4 pages of 4 bytes from the figure, copy this to the response
			if (figure.index != 255 && (4 * page) < ((0x2D * 4) - 16))
			{
				std::memcpy(&replyBuf[4], figure.data.data() + (4 * page), 16);
			}
		}
		replyBuf[20] = GenerateChecksum(replyBuf, 20);
	}

	void DimensionsUSB::WriteBlock(uint8 index, uint8 page, std::span<const uint8, 4> toWriteBuf,
								   std::array<uint8, 32>& replyBuf, uint8 sequence)
	{
		replyBuf[0] = 0x55;
		replyBuf[1] = 0x02;
		replyBuf[2] = sequence;
		replyBuf[3] = 0x00;

		// Index from game begins at 1 rather than 0, so minus 1 here
		if (const uint8 figureIndex = index - 1; figureIndex < 7)
		{
			DimensionsMini& figure = GetFigureByIndex(figureIndex);

			// Copy 4 bytes to the page on the figure requested by the game
			if (figure.index != 255 && page < 0x2D)
			{
				// Id is written to page 36
				if (page == 36)
				{
					figure.id = (uint32&)toWriteBuf[0];
				}
				std::memcpy(figure.data.data() + (page * 4), toWriteBuf.data(), 4);
			}
		}
		replyBuf[4] = GenerateChecksum(replyBuf, 4);
	}

	void DimensionsUSB::GetModel(std::span<const uint8, 8> buf, uint8 sequence,
								 std::array<uint8, 32>& replyBuf)
	{
		// Decrypt payload to 8 byte array, byte 1 is the index, 4-7 are the confirmation
		std::array<uint8, 8> value = Decrypt(buf, std::nullopt);
		uint8 index = value[0];
		uint32 conf = (uint32be&)value[4];
		// Response is the figure's id (little endian) followed by the confirmation from payload
		// Index from game begins at 1 rather than 0, so minus 1 here
		std::array<uint8, 8> valueToEncrypt = {};
		if (const uint8 figureIndex = index - 1; figureIndex < 7)
		{
			const DimensionsMini& figure = GetFigureByIndex(figureIndex);
			valueToEncrypt = {uint8(figure.id & 0xFF), uint8((figure.id >> 8) & 0xFF),
							  uint8((figure.id >> 16) & 0xFF), uint8((figure.id >> 24) & 0xFF),
							  value[4], value[5], value[6], value[7]};
		}
		std::array<uint8, 8> encrypted = Encrypt(valueToEncrypt, std::nullopt);
		replyBuf[0] = 0x55;
		replyBuf[1] = 0x0a;
		replyBuf[2] = sequence;
		replyBuf[3] = 0x00;
		memcpy(&replyBuf[4], encrypted.data(), encrypted.size());
		replyBuf[12] = GenerateChecksum(replyBuf, 12);
	}

	uint8 DimensionsUSB::GenerateChecksum(const std::array<uint8, 32>& data,
										  int num_of_bytes) const
	{
		int checksum = 0;
		for (int i = 0; i < num_of_bytes; i++)
		{
			checksum += data[i];
		}
		return (checksum & 0xFF);
	}

	// ---- Skylander.h
	constexpr uint16 SKY_BLOCK_COUNT = 0x40;
	constexpr uint16 SKY_BLOCK_SIZE = 0x10;
	constexpr uint16 SKY_FIGURE_SIZE = SKY_BLOCK_COUNT * SKY_BLOCK_SIZE;
	constexpr uint8 MAX_SKYLANDERS = 16;
	class SkylanderUSB {
	  public:
		struct Skylander final
		{
			uint8 status = 0;
			std::array<uint8, SKY_FIGURE_SIZE> data{};

			enum : uint8
			{
				REMOVED = 0,
				READY = 1,
				REMOVING = 2,
				ADDED = 3
			};
		};

		struct SkylanderLEDColor final
		{
			uint8 red = 0;
			uint8 green = 0;
			uint8 blue = 0;
		};

		// for each title, before its transfers start
		void Start();
		// wakes the reads still waiting, before the transfer workers stop
		void Close();
		// once they have
		void Stop();

		void Submit(const uint8* buf, uint32 length);
		std::array<uint8, 64> GetStatus();

	  public:
		static void RunCommand(void* ctx, const unsigned char* cmd, unsigned len);
		void ControlTransfer(uint8* buf, uint32 length);
		void PublishStatus();
		void Activate();
		void SetLeds(uint8 side, uint8 r, uint8 g, uint8 b);
		void QueryBlock(uint8 skyNum, uint8 block, uint8* replyBuf);
		void WriteBlock(uint8 skyNum, uint8 block, const uint8* toWriteBuf,
						uint8* replyBuf);

		hid_portal_t m_portal;
		bool m_started = false;
		// read by any transfer
		retro_atomic_int_t m_statusWord;
		retro_atomic_int_t m_active;
		retro_atomic_int_t m_interruptCounter;
		// the command runner's
		std::array<Skylander, MAX_SKYLANDERS> m_skylanders;
		bool m_activated = true;
		SkylanderLEDColor m_colorRight = {};
		SkylanderLEDColor m_colorLeft = {};
		SkylanderLEDColor m_colorTrap = {};
	};

	// ---- Skylander.cpp
	void SkylanderUSB::Start()
	{
		// a title loaded again without its unload in between
		Stop();
		for (auto& s : m_skylanders)
			s = {};
		m_activated = true;
		m_colorRight = {};
		m_colorLeft = {};
		m_colorTrap = {};
		retro_atomic_int_init(&m_statusWord, 0);
		retro_atomic_int_init(&m_active, 1);
		retro_atomic_int_init(&m_interruptCounter, 0);
		m_started = hid_portal_init(&m_portal, &SkylanderUSB::RunCommand, this);
	}

	void SkylanderUSB::Close()
	{
		if (m_started)
			hid_portal_close(&m_portal);
	}

	void SkylanderUSB::Stop()
	{
		if (m_started)
			hid_portal_free(&m_portal);
		m_started = false;
	}

	void SkylanderUSB::Submit(const uint8* buf, uint32 length)
	{
		if (m_started && !hid_portal_submit(&m_portal, buf, length))
			cemuLog_logDebug(LogType::Force, "Skylander portal: command dropped, {} queued", HID_PORTAL_SLOTS);
	}

	void SkylanderUSB::RunCommand(void* ctx, const unsigned char* cmd, unsigned len)
	{
		uint8 buf[HID_PORTAL_REPORT] = {};
		memcpy(buf, cmd, len);
		static_cast<SkylanderUSB*>(ctx)->ControlTransfer(buf, len);
	}

	void SkylanderUSB::ControlTransfer(uint8* buf, uint32 length)
	{
		std::array<uint8, 64> interruptResponse = {};
		switch (buf[0])
		{
		case 'A':
		{
			interruptResponse = {buf[0], buf[1], 0xFF, 0x77};
			Activate();
			break;
		}
		case 'C':
		{
			SetLeds(0x01, buf[1], buf[2], buf[3]);
			break;
		}
		case 'J':
		{
			SetLeds(buf[1], buf[2], buf[3], buf[4]);
			interruptResponse = {buf[0]};
			break;
		}
		case 'L':
		{
			uint8 side = buf[1];
			if (side == 0x02)
			{
				side = 0x04;
			}
			SetLeds(side, buf[2], buf[3], buf[4]);
			break;
		}
		case 'M':
		{
			interruptResponse = {buf[0], buf[1], 0x00, 0x19};
			break;
		}
		case 'Q':
		{
			const uint8 skyNum = buf[1] & 0xF;
			const uint8 block = buf[2];
			QueryBlock(skyNum, block, interruptResponse.data());
			break;
		}
		case 'R':
		{
			interruptResponse = {buf[0], 0x02, 0x1b};
			break;
		}
		case 'S':
		case 'V':
		{
			// No response needed
			break;
		}
		case 'W':
		{
			const uint8 skyNum = buf[1] & 0xF;
			const uint8 block = buf[2];
			WriteBlock(skyNum, block, &buf[3], interruptResponse.data());
			break;
		}
		default:
			cemuLog_logDebug(LogType::Force, "Skylander portal: unknown command {:02x}", buf[0]);
			break;
		}
		if (interruptResponse[0] != 0)
			hid_portal_report(&m_portal, interruptResponse.data());
		PublishStatus();
	}

	// what an interrupt read with no answer queued reports, from the state
	// only the command runner touches
	void SkylanderUSB::PublishStatus()
	{
		uint32 status = 0;
		for (int i = MAX_SKYLANDERS - 1; i >= 0; i--)
		{
			status <<= 2;
			status |= m_skylanders[i].status & 3;
		}
		retro_atomic_store_release_int(&m_statusWord, (int)status);
		retro_atomic_store_release_int(&m_active, m_activated ? 1 : 0);
	}

	void SkylanderUSB::Activate()
	{
		m_activated = true;
	}

	void SkylanderUSB::SetLeds(uint8 side, uint8 r, uint8 g, uint8 b)
	{
		if (side == 0x00)
		{
			m_colorRight.red = r;
			m_colorRight.green = g;
			m_colorRight.blue = b;
		}
		else if (side == 0x01)
		{
			m_colorRight.red = r;
			m_colorRight.green = g;
			m_colorRight.blue = b;

			m_colorLeft.red = r;
			m_colorLeft.green = g;
			m_colorLeft.blue = b;
		}
		else if (side == 0x02)
		{
			m_colorLeft.red = r;
			m_colorLeft.green = g;
			m_colorLeft.blue = b;
		}
		else if (side == 0x03)
		{
			m_colorTrap.red = r;
			m_colorTrap.green = g;
			m_colorTrap.blue = b;
		}
	}

	void SkylanderUSB::QueryBlock(uint8 skyNum, uint8 block, uint8* replyBuf)
	{
		const auto& skylander = m_skylanders[skyNum];

		replyBuf[0] = 'Q';
		replyBuf[2] = block;
		if ((skylander.status & 1) && block < SKY_BLOCK_COUNT)
		{
			replyBuf[1] = (0x10 | skyNum);
			memcpy(replyBuf + 3, skylander.data.data() + (16 * block), 16);
		}
		else
		{
			replyBuf[1] = skyNum;
		}
	}

	void SkylanderUSB::WriteBlock(uint8 skyNum, uint8 block,
								  const uint8* toWriteBuf, uint8* replyBuf)
	{
		auto& skylander = m_skylanders[skyNum];

		replyBuf[0] = 'W';
		replyBuf[2] = block;

		if ((skylander.status & 1) && block < SKY_BLOCK_COUNT)
		{
			replyBuf[1] = (0x10 | skyNum);
			memcpy(skylander.data.data() + (block * 16), toWriteBuf, 16);
		}
		else
		{
			replyBuf[1] = skyNum;
		}
	}

	std::array<uint8, 64> SkylanderUSB::GetStatus()
	{
		std::array<uint8, 64> interruptResponse = {};
		if (m_started && hid_portal_try_read(&m_portal, interruptResponse.data()))
			return interruptResponse;

		const uint32 status = (uint32)retro_atomic_load_acquire_int(&m_statusWord);
		const uint8 active = retro_atomic_load_acquire_int(&m_active) ? 0x01 : 0x00;
		const uint8 counter = (uint8)retro_atomic_fetch_add_int(&m_interruptCounter, 1);
		interruptResponse[0] = 0x53;
		memcpy(&interruptResponse[1], &status, sizeof(status));
		interruptResponse[5] = counter;
		interruptResponse[6] = active;
		return interruptResponse;
	}

} // namespace oracle
