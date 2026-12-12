
#include <iostream>

#include <opencv2/core.hpp>

int main() {
    cv::Mat image(3, 4, CV_8UC3, cv::Scalar(255, 0, 0));

    std::cout << "Image properties\n";
    std::cout << "Rows: " << image.rows << '\n';
    std::cout << "Columns: " << image.cols << '\n';
    std::cout << "Channels: " << image.channels() << '\n';
    std::cout << "Bytes per pixel: " << image.elemSize() << '\n';
    std::cout << "Total pixels: " << image.total() << '\n';
    std::cout << "Pixel data size: " << image.total() * image.elemSize() << '\n';
    std::cout << "Row stride: " << image.step[0] << '\n';

    cv::Mat shallowCopy(image);
    cv::Mat deepCopy(image.clone());

    std::cout << std::boolalpha;

    std::cout << "\nMemory ownership\n";
    std::cout << "Shallow copy shares memory: " << (shallowCopy.data == image.data) << '\n';

    std::cout << "Deep copy shares memory: " << (deepCopy.data == image.data) << '\n';

    shallowCopy.at<cv::Vec3b>(0, 0) = cv::Vec3b(0, 0, 255);

    std::cout << "\nAfter modifying the shallow copy\n";

    std::cout << "Original red channel: " << static_cast<int>(image.at<cv::Vec3b>(0, 0)[2]) << '\n';

    std::cout << "Deep copy red channel: " << static_cast<int>(deepCopy.at<cv::Vec3b>(0, 0)[2])
              << '\n';

    if (shallowCopy.data != image.data || deepCopy.data == image.data) {
        std::cerr << "Unexpected image ownership behaviour.\n";
        return EXIT_FAILURE;
    }

    if (image.at<cv::Vec3b>(0, 0)[2] != 255 || deepCopy.at<cv::Vec3b>(0, 0)[2] != 0) {
        std::cerr << "Unexpected pixel mutation behaviour.\n";
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
