#include "platform/music_load_queue.hpp"
#include "system/port_fault.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>
#include "platform/music_stream.hpp"
#include "enhancements/music_wav.hpp"
#include "enhancements/music_flac.hpp"
#include "system/perf.hpp"
#include <algorithm>
#include <cstring>
#if defined(OR2_HAVE_VORBIS)
#include <vorbis/vorbisfile.h>
#endif

namespace outrun::platform
{
	namespace
	{
		// PC table 771AD8 (names as the EXE spells them; the retail SD tree is
		// case-insensitive).
		constexpr const char* Tracks771ad8[MusicTrackCount]{"01_Splash_wave.ogg",
		                                                    "02_Magical_Sound_Shower.ogg",
		                                                    "03_Passing_Breeze.ogg",
		                                                    "04_Risky_Ride.ogg",
		                                                    "05_Shiny_World.ogg",
		                                                    "06_Night_Flight.ogg",
		                                                    "07_Life_was_a_Bore.ogg",
		                                                    "08_Radiation.ogg",
		                                                    "09_Night_Bird.ogg",
		                                                    "10_Splash_wave_1986.ogg",
		                                                    "11_Magical_Sound_Shower_1986.ogg",
		                                                    "12_Passing_Breeze_1986.ogg",
		                                                    "13_Shake_the_Street_1989.ogg",
		                                                    "14_Rush_a_Difficulty_1989.ogg",
		                                                    "15_Who_are_You_1989.ogg",
		                                                    "16_Keep_Your_Heart_1989.ogg",
		                                                    "17_Splash_Wave_EuroMix.ogg",
		                                                    "18_Magical_Sound_Shower_EuroMix.ogg",
		                                                    "19_Passing_Breeze_EuroMix.ogg",
		                                                    "20_Risky_Ride_Guitar_Mix.ogg",
		                                                    "21_Shake_the_Street_ARRANGED.ogg",
		                                                    "22_Who_are_you_ARRANGED.ogg",
		                                                    "23_Rush_a_difficulty_ARRANGED.ogg",
		                                                    "24_Keep_your_Heart_ ARRANGED.ogg",
		                                                    "25_Shiny_World_prototype.ogg",
		                                                    "26_Night_Flight_prototype.ogg",
		                                                    "27_Life_was_a_Bore_Instrumental.ogg",
		                                                    "28_Night_Flight_Instrumental.ogg",
		                                                    "LAST_WAVE.ogg",
		                                                    "SEGA441.ogg",
		                                                    "BEACH_WAVE.ogg",
		                                                    "TITLE_PATTERN1.ogg",
		                                                    "TITLE_01.ogg",
		                                                    "SEL_01_Splash_Wave.ogg",
		                                                    "SEL_02_Magical_Sound_Shower.ogg",
		                                                    "SEL_03_Passing_Breeze.ogg",
		                                                    "SEL_04_Risky_Ride.ogg",
		                                                    "SEL_05_Shiny_World.ogg",
		                                                    "SEL_06_Night_Flight.ogg",
		                                                    "SEL_07_Life_was_a_Bore.ogg",
		                                                    "SEL_08_Radiation.ogg",
		                                                    "SEL_09_Night_Bird.ogg",
		                                                    "SEL_10_Splash_Wave_1986.ogg",
		                                                    "SEL_11_Magical_Sound_Shower_1986.ogg",
		                                                    "SEL_12_Passing_Breeze_1986.ogg",
		                                                    "SEL_13_Shake_the_Street_1989.ogg",
		                                                    "SEL_14_Rush_a_Difficulty.ogg",
		                                                    "SEL_15_Who_are_You_1989.ogg",
		                                                    "SEL_16_Keep_Your_Heart_1989.ogg",
		                                                    "SEL_17_Splash_Wave_EuroMix.ogg",
		                                                    "SEL_18_Magical_Sound_Shower_EuroMix.ogg",
		                                                    "SEL_19_Passing_Breeze_EuroMix.ogg",
		                                                    "SEL_20_Risky_Ride_Guitar.ogg",
		                                                    "SEL_21_Shake_the_Street_ARRANGED.ogg",
		                                                    "SEL_22_Who_are_you_ARRANGED.ogg",
		                                                    "SEL_23_Rush_a_Difficulty_ARRANGED.ogg",
		                                                    "SEL_24_Keep_your_Heart_ARRANGED.ogg",
		                                                    "SEL_25_Shiny_World_Prototype.ogg",
		                                                    "SEL_26_Night_Flight_Prototype.ogg",
		                                                    "SEL_27_Life_was_a_Bore_Instrumental.ogg",
		                                                    "SEL_28_Night_Flight_Instrumental.ogg",
		                                                    "OR2ED1.ogg",
		                                                    "OR2ED2.ogg",
		                                                    "OR2ED3A.ogg",
		                                                    "OR2ED3B.ogg",
		                                                    "OR2ED4.ogg",
		                                                    "OR2ED5.ogg"};

		bool fail(std::string& e, const char* m)
		{
			e = m;
			return false;
		}
	}

	const char* music_track_name_771ad8(unsigned track)
	{
		return track < MusicTrackCount ? Tracks771ad8[track] : nullptr;
	}

	struct MusicStream::Impl
	{
		std::vector<std::uint8_t> file;
		std::size_t read_at{};
		bool open{}, loop{}, ended{};
		std::uint32_t rate{}, channels{};
		std::vector<std::int16_t> pending; // decoded source frames (stereo) not yet consumed
		std::size_t base{};                // index of pending[0] (frames)
		double position{};                 // source frame position of the next output frame
		// Port: music_wav (enhancements/music_wav.hpp): a RIFF WAVE file instead of Ogg Vorbis.
		bool wav{};
		enhancements::WavInfo wav_info;
		std::size_t wav_at{};
		// Port: music_wav, a FLAC file (enhancements/music_flac.hpp).
		bool flac{};
		enhancements::FlacInfo flac_info;
		std::size_t flac_at{};
		std::size_t loop_frame{}, loop_skip{};
		std::uint64_t flac_sample{};
		std::vector<std::int16_t> short_loop;
#if defined(OR2_HAVE_VORBIS)
		OggVorbis_File vf{};

		static std::size_t read(void* p, std::size_t size, std::size_t n, void* user)
		{
			auto& s = *static_cast<Impl*>(user);
			const std::size_t want = size * n, left = s.file.size() - s.read_at, take = std::min(want, left);
			std::memcpy(p, s.file.data() + s.read_at, take);
			s.read_at += take;
			return size ? take / size : 0;
		}

		static int seek(void* user, ogg_int64_t offset, int whence)
		{
			auto& s = *static_cast<Impl*>(user);
			std::int64_t to = offset;
			if (whence == SEEK_CUR)
				to += std::int64_t(s.read_at);
			else if (whence == SEEK_END)
				to += std::int64_t(s.file.size());
			if (to < 0 || to > std::int64_t(s.file.size()))
				return -1;
			s.read_at = std::size_t(to);
			return 0;
		}

		static long tell(void* user)
		{
			return long(static_cast<Impl*>(user)->read_at);
		}
#endif
		void close()
		{
#if defined(OR2_HAVE_VORBIS)
			if (open && !wav && !flac)
				ov_clear(&vf);
#endif
			wav = false;
			wav_at = 0;
			flac = false;
			flac_at = loop_frame = loop_skip = 0;
			flac_sample = 0;
			short_loop.clear();
			open = false;
			ended = false;
			pending.clear();
			base = 0;
			position = 0;
			file.clear();
			read_at = 0;
		}
	};

	MusicStream::MusicStream() : impl_(new Impl) {}

	MusicStream::~MusicStream()
	{
		impl_->close();
	}

	bool MusicStream::decoder_available()
	{
#if defined(OR2_HAVE_VORBIS)
		return true;
#else
		return false;
#endif
	}

	bool MusicStream::open(std::vector<std::uint8_t> file, bool loop, std::string& error)
	{
		auto& s = *impl_;
		s.close();
		if (enhancements::music_wav_parse(file, s.wav_info))
		{ // Port: music_wav
			s.file = std::move(file);
			s.wav = true;
			s.wav_at = 0;
			s.rate = s.wav_info.rate;
			s.channels = s.wav_info.channels;
			s.open = true;
			s.loop = loop;
			stats.rate = s.rate;
			stats.channels = s.channels;
			++stats.opens;
			return true;
		}
		if (enhancements::music_flac_parse(file, s.flac_info))
		{ // Port: music_wav, FLAC
			s.file = std::move(file);
			s.flac = true;
			s.flac_at = s.flac_info.first;
			s.rate = s.flac_info.rate;
			s.channels = s.flac_info.channels;
			s.open = true;
			s.loop = loop;
			stats.rate = s.rate;
			stats.channels = s.channels;
			++stats.opens;
			return true;
		}
#if defined(OR2_HAVE_VORBIS)
		s.file = std::move(file);
		s.read_at = 0;
		const ov_callbacks cb{&Impl::read, &Impl::seek, nullptr, &Impl::tell};
		if (ov_open_callbacks(&s, &s.vf, nullptr, 0, cb) != 0)
		{
			s.file.clear();
			return fail(error, "music: not an Ogg Vorbis stream");
		}
		const vorbis_info* info = ov_info(&s.vf, -1);
		if (!info || info->channels < 1 || info->channels > 2 || info->rate < 8000 || info->rate > 192000)
		{
			ov_clear(&s.vf);
			s.file.clear();
			return fail(error, "music: unsupported Vorbis layout");
		}
		s.open = true;
		s.loop = loop;
		s.rate = std::uint32_t(info->rate);
		s.channels = std::uint32_t(info->channels);
		stats.rate = s.rate;
		stats.channels = s.channels;
		++stats.opens;
		return true;
#else
		(void)file;
		(void)loop;
		return fail(error, "music: no Vorbis decoder in this build");
#endif
	}

	bool MusicStream::prime(std::string& error)
	{
		return !impl_->open || impl_->ended || !impl_->pending.empty() || refill(error);
	}

	void MusicStream::swap(MusicStream& other) noexcept
	{
		impl_.swap(other.impl_);
		std::swap(stats, other.stats);
	}

	void MusicStream::stop()
	{
		if (impl_->open)
			++stats.stops;
		impl_->close();
	}

	bool MusicStream::playing() const
	{
		return impl_->open && !impl_->ended;
	}

	bool MusicStream::refill(std::string& error)
	{
		OR2_PERF_ZONE("music stream decode");
		if (impl_->wav)
		{ // Port: music_wav, 2048 frames at a time
			auto& s = *impl_;
			if (s.wav_at >= s.wav_info.size)
			{
				if (!s.loop)
				{
					s.ended = true;
					++stats.ends;
					return true;
				}
				s.wav_at = 0;
				++stats.loops;
			}
			s.wav_at = enhancements::music_wav_decode(s.file, s.wav_info, s.wav_at, 2048, s.pending);
			return true;
		}
		if (impl_->flac)
		{ // Port: music_wav, one FLAC frame at a time
			auto& s = *impl_;
			for (int attempt = 0; attempt < 2; ++attempt)
			{
				const auto& info = s.flac_info;
				const bool tagged = s.loop && info.loop_end != 0;
				std::size_t skip = 0;
				if (tagged && s.flac_sample == info.loop_end && s.loop_frame)
				{
					// Avoid repeatedly decoding a full frame for very short loops.
					if (!s.short_loop.empty())
					{
						s.pending.insert(s.pending.end(), s.short_loop.begin(), s.short_loop.end());
						++stats.loops;
						return true;
					}
					s.flac_at = s.loop_frame;
					s.flac_sample = info.loop_start;
					skip = s.loop_skip;
					++stats.loops;
				}
				else if (s.flac_at >= info.size)
				{
					if (!s.loop)
					{
						s.ended = true;
						++stats.ends;
						return true;
					}
					s.flac_at = info.first;
					s.flac_sample = 0;
					++stats.loops;
				}

				const auto frame = s.flac_at;
				const auto had = s.pending.size();
				s.flac_at = enhancements::music_flac_decode(s.file, info, frame, s.pending);
				if (s.pending.size() == had)
					continue;
				if (tagged)
				{
					// Remember the compressed frame containing the start. Both points
					// can fall inside the same frame. Keep previously queued PCM intact.
					const auto frames = (s.pending.size() - had) / 2;
					if (!s.loop_frame && info.loop_start >= s.flac_sample && info.loop_start < s.flac_sample + frames)
					{
						s.loop_frame = frame;
						s.loop_skip = std::size_t(info.loop_start - s.flac_sample);
					}
					if (skip)
						s.pending.erase(s.pending.begin() + had, s.pending.begin() + had + skip * 2);
					s.flac_sample += frames - skip;
					if (s.flac_sample > info.loop_end)
					{
						s.pending.resize(s.pending.size() - std::size_t(s.flac_sample - info.loop_end) * 2);
						s.flac_sample = info.loop_end;
					}
					if (frame == s.loop_frame && s.flac_sample == info.loop_end && !skip)
						s.short_loop.assign(s.pending.begin() + had + s.loop_skip * 2, s.pending.end());
				}
				return true;
			}
			return fail(error, "music: no FLAC frame after a loop");
		}
#if defined(OR2_HAVE_VORBIS)
		auto& s = *impl_;
		char raw[8192];
		int section = 0;
		for (int attempt = 0; attempt < 4; ++attempt)
		{
			const long got = ov_read(&s.vf, raw, sizeof raw, 0, 2, 1, &section);
			if (got > 0)
			{
				const std::size_t samples = std::size_t(got) / 2u;
				const auto* p = reinterpret_cast<const std::int16_t*>(raw);
				if (s.channels == 2)
					s.pending.insert(s.pending.end(), p, p + samples);
				else
					for (std::size_t i = 0; i < samples; ++i)
					{
						s.pending.push_back(p[i]);
						s.pending.push_back(p[i]);
					}
				return true;
			}
			if (got == 0)
			{
				if (!s.loop)
				{
					s.ended = true;
					++stats.ends;
					return true;
				}
				if (ov_raw_seek(&s.vf, 0) != 0)
					return fail(error, "music: loop seek failed");
				++stats.loops;
				continue;
			}
			if (got == OV_HOLE)
				continue; // interruption in the data: skip
			return fail(error, "music: Vorbis decode error");
		}
		return fail(error, "music: no data after a loop seek");
#else
		return fail(error, "music: no Vorbis decoder in this build");
#endif
	}

	bool MusicStream::mix_add(double* acc, std::size_t frames, double gain, std::string& error)
	{
		OR2_PERF_ZONE("music stream mixing");
		auto& s = *impl_;
		if (!s.open || s.ended)
			return true;
		const double step = double(s.rate) / 48000.0;
		for (std::size_t f = 0; f < frames; ++f)
		{
			const std::size_t index = std::size_t(s.position);
			// frames index and index+1 (relative to base) must be decoded
			while (!s.ended && (index + 2u - s.base) * 2u > s.pending.size())
				if (!refill(error))
					return false;
			const std::size_t have = s.pending.size() / 2u;
			if (index - s.base >= have)
				break; // stream finished
			const std::size_t i0 = index - s.base, i1 = std::min(i0 + 1u, have - 1u);
			const double fraction = s.position - double(index);
			const double l = s.pending[i0 * 2] + (s.pending[i1 * 2] - s.pending[i0 * 2]) * fraction;
			const double r = s.pending[i0 * 2 + 1] + (s.pending[i1 * 2 + 1] - s.pending[i0 * 2 + 1]) * fraction;
			acc[f * 2] += l * gain;
			acc[f * 2 + 1] += r * gain;
			s.position += step;
			++stats.frames;
		}
		// drop the consumed source frames
		const std::size_t consumed = std::size_t(s.position) - s.base;
		if (consumed > 4096u && consumed * 2u <= s.pending.size())
		{
			s.pending.erase(s.pending.begin(), s.pending.begin() + std::ptrdiff_t(consumed * 2u));
			s.base += consumed;
		}
		if (s.ended && std::size_t(s.position) - s.base >= s.pending.size() / 2u)
			s.close();
		return true;
	}

	struct MusicLoadQueue::Impl
	{
		struct Job
		{
			std::uint64_t generation{};
			unsigned track{};
			bool loop{};
			Reader read;
		};

		struct Ready
		{
			std::uint64_t generation{};
			unsigned track{};
			bool ok{};
			MusicStream stream;
			std::string error;
			std::unique_ptr<Ready> next;
		};

		std::mutex mutex;
		std::condition_variable wake;
		std::thread thread;
		std::function<void()> join;
		bool running{}, quit{};
		std::uint64_t generation{};
		std::unique_ptr<Job> pending;
		std::unique_ptr<Ready> ready, retired;

		void retire(std::unique_ptr<Ready> item)
		{
			item->next = std::move(retired);
			retired = std::move(item);
		}

		void retire_ready()
		{
			if (ready)
				retire(std::move(ready));
		}

		static void destroy(std::unique_ptr<Ready> items)
		{
			// An iterative drain also bounds the stack during rapid track changes.
			while (items)
			{
				auto next = std::move(items->next);
				items = std::move(next);
			}
		}

		void work()
		{
			for (;;)
			{
				std::unique_ptr<Job> job;
				std::unique_ptr<Ready> garbage;
				{
					std::unique_lock<std::mutex> lock(mutex);
					wake.wait(lock, [this] { return quit || pending || retired; });
					garbage = std::move(retired);
					if (!quit)
						job = std::move(pending);
					else
					{
						lock.unlock();
						destroy(std::move(garbage));
						return;
					}
				}
				destroy(std::move(garbage));
				if (!job)
					continue;
				auto result = std::make_unique<Ready>();
				result->generation = job->generation;
				result->track = job->track;
				try
				{
					std::vector<std::uint8_t> bytes;
					result->ok = job->read(bytes, result->error) &&
					             result->stream.open(std::move(bytes), job->loop, result->error) &&
					             result->stream.prime(result->error);
				}
				catch (const std::exception& e)
				{
					OR2_PORT_FAULT();
					result->error = e.what();
				}
				catch (...)
				{
					OR2_PORT_FAULT();
					result->error = "music: background preparation failed";
				}
				{
					std::lock_guard<std::mutex> lock(mutex);
					if (!quit && job->generation == generation)
						ready.swap(result);
				}
				// Stale results, replaced results and their readers die on this thread.
			}
		}
	};

	MusicLoadQueue::MusicLoadQueue() : impl_(std::make_unique<Impl>()) {}

	MusicLoadQueue::~MusicLoadQueue()
	{
		shutdown();
	}

	bool MusicLoadQueue::request(unsigned track, bool loop, Reader read, std::string& error)
	{
		auto& s = *impl_;
		error.clear();
		std::lock_guard<std::mutex> lock(s.mutex);
		try
		{
			if (!s.running)
			{
				s.quit = false;
				if (spawn)
					s.join = spawn([&s] { s.work(); });
				else
					s.thread = std::thread([&s] { s.work(); });
				s.running = true;
			}
			auto job = std::make_unique<Impl::Job>();
			job->generation = ++s.generation;
			job->track = track;
			job->loop = loop;
			job->read = std::move(read);
			s.pending = std::move(job);
			s.retire_ready();
			s.wake.notify_one();
			return true;
		}
		catch (const std::exception& e)
		{
			OR2_PORT_FAULT();
			error = e.what();
			return false;
		}
	}

	void MusicLoadQueue::cancel(MusicStream& stream)
	{
		auto& s = *impl_;
		std::lock_guard<std::mutex> lock(s.mutex);
		++s.generation;
		s.pending.reset();
		s.retire_ready();
		if (s.running)
		{
			auto old = std::make_unique<Impl::Ready>();
			const auto stats = stream.stats;
			const bool playing = stream.playing();
			stream.swap(old->stream);
			stream.stats = stats;
			if (playing)
				++stream.stats.stops;
			s.retire(std::move(old));
			s.wake.notify_one();
		}
		else
			stream.stop();
	}

	MusicLoadQueue::Result MusicLoadQueue::poll(MusicStream& stream, unsigned& track, std::string& error)
	{
		auto& s = *impl_;
		std::lock_guard<std::mutex> lock(s.mutex);
		if (!s.ready || s.ready->generation != s.generation)
			return Result::Pending;
		const bool ok = s.ready->ok;
		track = s.ready->track;
		error.swap(s.ready->error);
		if (ok)
		{
			const auto stats = stream.stats;
			stream.swap(s.ready->stream);
			stream.stats.opens += stats.opens;
			stream.stats.stops += stats.stops;
			stream.stats.frames += stats.frames;
			stream.stats.loops += stats.loops;
			stream.stats.ends += stats.ends;
		}
		s.retire(std::move(s.ready));
		s.wake.notify_one();
		return ok ? Result::Started : Result::Failed;
	}

	void MusicLoadQueue::shutdown()
	{
		auto& s = *impl_;
		{
			std::lock_guard<std::mutex> lock(s.mutex);
			s.quit = true;
			++s.generation;
			s.wake.notify_one();
		}
		if (s.join)
		{
			s.join();
			s.join = {};
		}
		else if (s.thread.joinable())
			s.thread.join();
		std::lock_guard<std::mutex> lock(s.mutex);
		s.running = false;
		s.pending.reset();
		s.ready.reset();
		Impl::destroy(std::move(s.retired));
	}
}
