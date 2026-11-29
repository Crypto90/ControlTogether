// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The lab for frame generation (gui/src/framegen.cpp, docs/frame-generation.md). For each folder of a 60 fps
// clip as PNG files in order, it takes frames 1 and 3, 3 and 5, ... as the pair a 30 fps stream would have,
// makes the picture in between, and compares it with the real frame 2, 4, ...: PSNR of the brightness, and
// beside it what blending the two and repeating the first would score. Headless, on Vulkan (on the Mac
// through MoltenVK: point VK_ICD_FILENAMES at a MoltenVK_icd.json, such as the installed app's).
//
//   framegen-lab [--out DIR] [--set name=value ...] CLIP_DIR...
//
// --out writes, for the first pairs of each clip, the picture made, the real one and the two side by side.
// --set changes a value of FrameGen::Tuning (search, zero_bias, smooth, occlusion_lo, occlusion_hi,
// poor_lo, poor_hi, cut) for trying values without building again.

#include "framegen.h"

#include <libplacebo/vulkan.h>

#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>

namespace {

double LumaPsnr(const QImage &x, const QImage &y)
{
	double sum = 0;
	const int w = x.width(), h = x.height();
	for (int j = 0; j < h; j++) {
		const uchar *a = x.constScanLine(j);
		const uchar *b = y.constScanLine(j);
		for (int i = 0; i < w; i++) {
			const double la = 0.2126 * a[i * 4] + 0.7152 * a[i * 4 + 1] + 0.0722 * a[i * 4 + 2];
			const double lb = 0.2126 * b[i * 4] + 0.7152 * b[i * 4 + 1] + 0.0722 * b[i * 4 + 2];
			sum += (la - lb) * (la - lb);
		}
	}
	const double mse = sum / (static_cast<double>(w) * h);
	return mse <= 1e-9 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
}

QImage Blend(const QImage &a, const QImage &b)
{
	QImage out(a.size(), QImage::Format_RGBA8888);
	for (int j = 0; j < a.height(); j++) {
		const uchar *x = a.constScanLine(j);
		const uchar *y = b.constScanLine(j);
		uchar *o = out.scanLine(j);
		for (int i = 0; i < a.width() * 4; i++)
			o[i] = static_cast<uchar>((x[i] + y[i] + 1) / 2);
	}
	return out;
}

pl_tex Upload(pl_gpu gpu, const QImage &img)
{
	struct pl_tex_params params = {};
	params.w = img.width();
	params.h = img.height();
	params.format = pl_find_named_fmt(gpu, "rgba8");
	params.sampleable = true;
	params.initial_data = img.constBits();
	return pl_tex_create(gpu, &params);
}

QImage Download(pl_gpu gpu, pl_tex tex)
{
	QImage img(tex->params.w, tex->params.h, QImage::Format_RGBA8888);
	struct pl_tex_transfer_params tp = {};
	tp.tex = tex;
	tp.ptr = img.bits();
	tp.row_pitch = static_cast<size_t>(img.bytesPerLine());
	if (!pl_tex_download(gpu, &tp))
		return QImage();
	return img;
}

bool SetTuning(FrameGen::Tuning &t, const char *spec)
{
	const char *eq = std::strchr(spec, '=');
	if (!eq)
		return false;
	const std::string name(spec, eq);
	const double v = std::atof(eq + 1);
	if (name == "search") t.search = static_cast<int>(v);
	else if (name == "zero_bias") t.zero_bias = static_cast<float>(v);
	else if (name == "smooth") t.smooth = static_cast<float>(v);
	else if (name == "occlusion_lo") t.occlusion_lo = static_cast<float>(v);
	else if (name == "occlusion_hi") t.occlusion_hi = static_cast<float>(v);
	else if (name == "poor_lo") t.poor_lo = static_cast<float>(v);
	else if (name == "poor_hi") t.poor_hi = static_cast<float>(v);
	else if (name == "cut") t.cut = static_cast<float>(v);
	else if (name == "leave") t.leave = static_cast<float>(v);
	else return false;
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	QGuiApplication app(argc, argv); // QImage's PNG plugin
	QString out_dir;
	int bench = 0;
	FrameGen::Tuning tuning;
	QStringList clips;
	for (int i = 1; i < argc; i++) {
		if (!std::strcmp(argv[i], "--out") && i + 1 < argc)
			out_dir = argv[++i];
		else if (!std::strcmp(argv[i], "--bench") && i + 1 < argc)
			bench = std::atoi(argv[++i]);
		else if (!std::strcmp(argv[i], "--set") && i + 1 < argc) {
			if (!SetTuning(tuning, argv[++i])) {
				std::fprintf(stderr, "unknown --set %s\n", argv[i]);
				return 2;
			}
		} else
			clips << argv[i];
	}
	if (clips.isEmpty()) {
		std::fprintf(stderr, "usage: framegen-lab [--out DIR] [--set name=value ...] CLIP_DIR...\n");
		return 2;
	}

	struct pl_log_params log_params = {};
	log_params.log_cb = pl_log_color;
	log_params.log_level = PL_LOG_WARN;
	pl_log log = pl_log_create(PL_API_VER, &log_params);
	struct pl_vk_inst_params inst_params = {};
	pl_vk_inst inst = pl_vk_inst_create(log, &inst_params);
	if (!inst) {
		std::fprintf(stderr, "no Vulkan: set VK_ICD_FILENAMES to a MoltenVK_icd.json\n");
		return 1;
	}
	struct pl_vulkan_params vk_params = {};
	vk_params.instance = inst->instance;
	vk_params.get_proc_addr = inst->get_proc_addr;
	vk_params.allow_software = true;
	pl_vulkan vk = pl_vulkan_create(log, &vk_params);
	if (!vk) {
		std::fprintf(stderr, "no Vulkan device\n");
		return 1;
	}
	pl_gpu gpu = vk->gpu;
	int failed = 0;
	{
		FrameGen gen(gpu, log);
		gen.tuning = tuning;
		if (!gen.Usable()) {
			std::fprintf(stderr, "frame generation is not usable on this GPU\n");
			return 1;
		}
		std::printf("%-10s %6s  %8s %8s %8s  %9s %8s\n", "clip", "pairs", "made", "blend", "repeat", "motion ms", "draw ms");
		for (const QString &clip : clips) {
			const QStringList files = QDir(clip).entryList({ "*.png" }, QDir::Files, QDir::Name);
			std::vector<QImage> frames;
			for (const QString &f : files)
				frames.push_back(QImage(QDir(clip).filePath(f)).convertToFormat(QImage::Format_RGBA8888));
			if (frames.size() < 3) {
				std::fprintf(stderr, "%s: fewer than 3 frames\n", qPrintable(clip));
				failed++;
				continue;
			}
			struct pl_tex_params op = {};
			op.w = frames[0].width();
			op.h = frames[0].height();
			op.format = pl_find_named_fmt(gpu, "rgba8");
			op.renderable = true;
			op.host_readable = true;
			op.storable = (op.format->caps & PL_FMT_CAP_STORABLE) != 0;
			pl_tex out = pl_tex_create(gpu, &op);
			double made = 0, blend = 0, repeat = 0, ms = 0, draw_ms = 0;
			int pairs = 0;
			const QString name = QDir(clip).dirName();
			for (size_t i = 0; i + 2 < frames.size(); i += 2) {
				pl_tex a = Upload(gpu, frames[i]);
				pl_tex b = Upload(gpu, frames[i + 2]);
				pl_gpu_finish(gpu);
				const auto t0 = std::chrono::steady_clock::now();
				bool ok = gen.SetPair(a, b, i + 1, i + 3);
				pl_gpu_finish(gpu);
				const auto t1 = std::chrono::steady_clock::now();
				ok = ok && gen.Draw(0.5f, out);
				pl_gpu_finish(gpu);
				const auto t2 = std::chrono::steady_clock::now();
				ms += std::chrono::duration<double, std::milli>(t1 - t0).count();
				draw_ms += std::chrono::duration<double, std::milli>(t2 - t1).count();
				const QImage img = ok ? Download(gpu, out) : QImage();
				pl_tex_destroy(gpu, &a);
				pl_tex_destroy(gpu, &b);
				if (img.isNull()) {
					std::fprintf(stderr, "%s: pair %zu failed\n", qPrintable(name), i);
					failed++;
					break;
				}
				if (getenv("FG_DUMP") && pairs == 1) {
					// The motion field of the second pair, row by row: x of each grid point in picture pixels
					pl_tex m = gen.Motion();
					std::vector<uint16_t> half(static_cast<size_t>(m->params.w) * m->params.h * 4);
					struct pl_tex_transfer_params tp = {};
					tp.tex = m;
					tp.ptr = half.data();
					tp.row_pitch = static_cast<size_t>(m->params.w) * 8;
					// Not host_readable: copy through a readable texture of the same format
					struct pl_tex_params rp = m->params;
					rp.host_readable = true;
					rp.renderable = false;
					rp.storable = false;
					rp.sampleable = false;
					rp.blit_dst = true;
					pl_tex readable = pl_tex_create(gpu, &rp);
					struct pl_tex_blit_params bp = {};
					bp.src = m;
					bp.dst = readable;
					if (readable && m->params.blit_src)
						pl_tex_blit(gpu, &bp);
					tp.tex = readable;
					if (readable && pl_tex_download(gpu, &tp)) {
						auto f = [](uint16_t h) { const int e = (h >> 10) & 31, mant = h & 1023; const float s = (h & 0x8000) ? -1.f : 1.f;
							return e == 0 ? s * mant / 16777216.f : s * std::ldexp(1.f + mant / 1024.f, e - 15); };
						const float scale = static_cast<float>(op.w) / gen.MotionLevelWidth();
						for (int y = 0; y < m->params.h; y += 6) {
							std::printf("row %3d:", y);
							for (int x = 0; x < m->params.w; x += 4)
								std::printf(" %4.0f", f(half[(static_cast<size_t>(y) * m->params.w + x) * 4]) * scale);
							std::printf("\n");
						}
					} else
						std::printf("motion not readable (blit_src %d)\n", m->params.blit_src);
					pl_tex_destroy(gpu, &readable);
				}
				const QImage &truth = frames[i + 1];
				made += LumaPsnr(img, truth);
				blend += LumaPsnr(Blend(frames[i], frames[i + 2]), truth);
				repeat += LumaPsnr(frames[i], truth);
				pairs++;
				if (!out_dir.isEmpty() && pairs <= 3) {
					QDir().mkpath(out_dir);
					const QString base = QString("%1/%2-%3").arg(out_dir, name).arg(pairs);
					img.save(base + "-made.png");
					QImage side(img.width() * 2, img.height(), QImage::Format_RGBA8888);
					QPainter p(&side);
					p.drawImage(0, 0, img);
					p.drawImage(img.width(), 0, truth);
					p.end();
					side.save(base + "-made-vs-real.png");
				}
			}
			// The GPU's own pace: a pair's motion and two pictures in between, many times without waiting
			if (bench > 0 && frames.size() >= 3) {
				pl_tex a = Upload(gpu, frames[0]);
				pl_tex b = Upload(gpu, frames[2]);
				gen.SetPair(a, b);
				gen.Draw(0.5f, out);
				pl_gpu_finish(gpu);
				const auto t0 = std::chrono::steady_clock::now();
				for (int k = 0; k < bench; k++) {
					// As in a stream: each pair's first picture is the last pair's second
					gen.SetPair(k % 2 ? b : a, k % 2 ? a : b, k + 1, k + 2);
					gen.Draw(0.25f, out);
					gen.Draw(0.75f, out);
				}
				pl_gpu_finish(gpu);
				const double each = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / bench;
				std::printf("%-10s bench: %.2f ms for a pair and two pictures in between\n", qPrintable(name), each);
				pl_tex_destroy(gpu, &a);
				pl_tex_destroy(gpu, &b);
			}
			pl_tex_destroy(gpu, &out);
			if (pairs)
				std::printf("%-10s %6d  %8.2f %8.2f %8.2f  %9.2f %8.2f\n", qPrintable(name), pairs, made / pairs, blend / pairs, repeat / pairs, ms / pairs, draw_ms / pairs);
		}
	}
	pl_vulkan_destroy(&vk);
	pl_vk_inst_destroy(&inst);
	pl_log_destroy(&log);
	return failed ? 1 : 0;
}
