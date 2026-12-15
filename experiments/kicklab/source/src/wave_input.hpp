// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

// WinMM delivers input buffers to the window. Storage is allocated before
// recording and reused for each buffer so the queue never waits for a disk write.
class WaveInput {
public:
    ~WaveInput() { stop(nullptr); }
    bool recording() const { return device != nullptr; }
    int frames() const { return int(samples.size()) / channels; }
    int channelCount() const { return channels; }
    const std::vector<int16_t>& data() const { return samples; }

    MMRESULT start(HWND window, UINT id) {
        if (device)
            return MMSYSERR_ALLOCATED;
        std::vector<int16_t> reserve;
        reserve.reserve(MaxFrames * 2);
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nSamplesPerSec = lab::Rate;
        format.wBitsPerSample = 16;
        MMRESULT result = WAVERR_BADFORMAT;
        for (int count : {2, 1}) {
            format.nChannels = WORD(count);
            format.nBlockAlign = WORD(count * 2);
            format.nAvgBytesPerSec = lab::Rate * format.nBlockAlign;
            result =
                waveInOpen(&device, id, &format, reinterpret_cast<DWORD_PTR>(window), 0, CALLBACK_WINDOW);
            if (result == MMSYSERR_NOERROR) {
                channels = count;
                break;
            }
        }
        if (result != MMSYSERR_NOERROR) {
            device = nullptr;
            return result;
        }
        samples.swap(reserve);
        for (int i = 0; i < BufferCount; ++i) {
            auto& header = headers[i];
            header = {};
            header.lpData = reinterpret_cast<LPSTR>(buffers[i].data());
            header.dwBufferLength = DWORD(BufferFrames * channels * 2);
            result = waveInPrepareHeader(device, &header, sizeof(WAVEHDR));
            if (result == MMSYSERR_NOERROR)
                result = waveInAddBuffer(device, &header, sizeof(WAVEHDR));
            if (result != MMSYSERR_NOERROR) {
                stop(window);
                return result;
            }
        }
        result = waveInStart(device);
        if (result != MMSYSERR_NOERROR)
            stop(window);
        return result;
    }

    MMRESULT receive(HWND window, HWAVEIN source, WAVEHDR* header) {
        if (!device || device != source || !header)
            return MMSYSERR_NOERROR;
        append(*header);
        if (frames() >= MaxFrames) {
            stop(window);
            return MMSYSERR_NOERROR;
        }
        header->dwBytesRecorded = 0;
        const auto result = waveInAddBuffer(device, header, sizeof(WAVEHDR));
        if (result != MMSYSERR_NOERROR)
            stop(window);
        return result;
    }

    void stop(HWND window) {
        if (!device)
            return;
        waveInReset(device);
        if (window) {
            MSG message{};
            while (PeekMessageW(&message, window, MM_WIM_DATA, MM_WIM_DATA, PM_REMOVE)) {
                if (reinterpret_cast<HWAVEIN>(message.wParam) == device)
                    append(*reinterpret_cast<WAVEHDR*>(message.lParam));
            }
        }
        for (auto& header : headers)
            if (header.dwFlags & WHDR_PREPARED)
                waveInUnprepareHeader(device, &header, sizeof(WAVEHDR));
        waveInClose(device);
        device = nullptr;
    }

    void clear() {
        if (!device)
            samples.clear();
    }

private:
    static constexpr int MaxFrames = lab::Rate * 60, BufferCount = 8, BufferFrames = 1024;
    HWAVEIN device = nullptr;
    int channels = 2;
    std::array<WAVEHDR, BufferCount> headers{};
    std::array<std::array<int16_t, BufferFrames * 2>, BufferCount> buffers{};
    std::vector<int16_t> samples;

    void append(const WAVEHDR& header) {
        const auto* begin = reinterpret_cast<const int16_t*>(header.lpData);
        const auto payload = std::min(header.dwBytesRecorded, header.dwBufferLength) / sizeof(int16_t);
        const auto count =
            std::min(payload - payload % channels, std::size_t(MaxFrames * channels) - samples.size());
        if (count)
            samples.insert(samples.end(), begin, begin + count);
    }
};
