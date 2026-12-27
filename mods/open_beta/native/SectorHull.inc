	// A cutscene camera can have an invalid basis for one frame (Chaperone).
	// Skip this scan before NaNs break the ordering required by sort.
	for (const auto &point : points)
		if (!std::isfinite(point.x) || !std::isfinite(point.y)) return 0;
	std::sort(points, points + 5, [](Point a, Point b) {
		return a.x < b.x || (a.x == b.x && a.y < b.y);
	});
	auto cross = [](Point a, Point b, Point c) {
		return (double(b.x)-a.x)*(double(c.y)-a.y) - (double(b.y)-a.y)*(double(c.x)-a.x);
	};
	Point hull[10];
	int n = 0;
	for (int j = 0; j < 5; ++j) {
		while (n >= 2 && cross(hull[n-2], hull[n-1], points[j]) <= 0) --n;
		hull[n++] = points[j];
	}
	const int lower = n;
	for (int j = 3; j >= 0; --j) {
		while (n > lower && cross(hull[n-2], hull[n-1], points[j]) <= 0) --n;
		hull[n++] = points[j];
	}
	if (--n < 3 || n > 5) return 3;
	std::memcpy(output,hull,sizeof(Point)*n);
	return n;