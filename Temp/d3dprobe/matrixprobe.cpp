#include <windows.h>
#include <gdiplus.h>
#include <cstdio>
#pragma comment(lib, "gdiplus.lib")

static void Dump(const char* label, Gdiplus::Matrix& m)
{
	Gdiplus::REAL e[6]{};
	m.GetElements(e);
	Gdiplus::PointF p(3.0f, 4.0f);
	m.TransformPoints(&p, 1);
	std::printf("%s: [%.4f %.4f; %.4f %.4f; %.4f %.4f] p=(%.4f,%.4f)\n", label,
		e[0], e[1], e[2], e[3], e[4], e[5], p.X, p.Y);
}

int main()
{
	Gdiplus::GdiplusStartupInput in;
	ULONG_PTR token = 0;
	Gdiplus::GdiplusStartup(&token, &in, nullptr);

	{
		Gdiplus::Matrix m;
		Dump("identity", m);
		m.Translate(10, 0);
		Dump("translate", m);
		m.Scale(2, 3);
		Dump("scale", m);
		m.Rotate(30);
		Dump("rotate", m);
	}
	{
		Gdiplus::Matrix m;
		m.RotateAt(45, Gdiplus::PointF(5, 5));
		Dump("rotateAt", m);
	}
	{
		Gdiplus::Matrix m;
		m.Translate(-5, -5);
		Dump("translate -5", m);
		m.Rotate(45);
		Dump("then rotate", m);
		m.Translate(5, 5);
		Dump("then translate 5", m);
	}
	{
		Gdiplus::Matrix m;
		m.Scale(2, 3);
		Dump("scale only", m);
		m.Rotate(30);
		Dump("scale+rotate", m);
	}
	Gdiplus::GdiplusShutdown(token);
	return 0;
}
