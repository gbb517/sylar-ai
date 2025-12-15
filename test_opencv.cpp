#include <opencv2/opencv.hpp>

int main() {
    cv::Mat image = cv::imread("example.jpg", cv::IMREAD_COLOR);
    if(image.empty()) {
        std::cout << "Image not found!" << std::endl;
        return -1;
    }
    cv::imshow("Image", image);
    cv::waitKey(0);
    return 0;
}
